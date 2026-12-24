#include "PluginNodes.h"
#include "CarWatch.h"
#include "SupervisorWatch.h"

#include "system/ivx_plugin/ivx_plugin.pb.h"  // the generated header names its types and does not include it
#include "lib/CorePort.hh"
#include "lib/DialPort.hh"

#include "HeartbeatPublisher.hh"
#include "NodeLibrary.hh"
#include "TimerService.hh"
#include "TipcMux.hh"

#include <cstdio>
#include <map>
#include <mutex>

namespace system_ivi_core {

void CorePort::init(CorePortState&) {}
void CorePort::handle_info(const char*, CorePortState&) {}

PluginAttached CorePort::handle_call(const PluginAttach& m, CorePortState& s) {
    PluginAttached out{};
    const bool known = m.start[0] && s.attach(m.plugin, m.name, m.start, m.nina);
    out.reason = known ? system_ivx_plugin_PluginReason_PluginReason_PLUGIN_OK
                       : system_ivx_plugin_PluginReason_PluginReason_PLUGIN_NO_SUCH;
    return out;
}

}  // namespace system_ivi_core

namespace system_dials {

void DialPort::init(DialPortState&) {}
void DialPort::handle_info(const char*, DialPortState&) {}
void DialPort::handle_cast(const DialMoved& m, DialPortState& s) { s.moved(m.move); }

}  // namespace system_dials

namespace ivx {
namespace {

namespace rt = ::theia::runtime;
using system_ivi_core::CorePort;
using system_dials::DialPort;

std::string consumer(const QString& name) { return name.toStdString() + IVX_VIEW_NODE(""); }

class CoreNode final : public PluginNodes {
public:
    CoreNode() {
        rt::set_process_timers(&timers_);
        rt::set_process_mux(&mux_);
        node_.state().attach = [this](uint32_t id, const char* name, const char* start, const char* nina) {
            {
                const std::lock_guard lock(mutex_);
                const auto at = names_.find(id);
                if (at == names_.end() || at->second != name) return false;
            }
            attached(id, QString::fromUtf8(start), QString::fromUtf8(nina));
            return true;
        };
        dials_.state().moved = [this](system_dials_DialMove move) {
            using namespace system_dials;
            switch (move) {
            case DIAL_LEFT_BACK: return dial(Dial::LeftBack);
            case DIAL_LEFT_PRESSED: return dial(Dial::LeftPressed);
            case DIAL_LEFT_FORWARD: return dial(Dial::LeftForward);
            case DIAL_RIGHT_BACK: return dial(Dial::RightBack);
            case DIAL_RIGHT_PRESSED: return dial(Dial::RightPressed);
            case DIAL_RIGHT_FORWARD: return dial(Dial::RightForward);
            default: return;
            }
        };
    }
    ~CoreNode() override {
        supervisor_.reset();
        watch_.reset();
        beat_.reset();
        mux_.stop();
        if (turning_) dials_.stop("end");
        if (serving_) node_.stop("end");
    }

    QString problem(const PluginManifest& plugin) const override {
        rt::LibraryIds ids;
        std::string why;
        if (!rt::read_library_ids(plugin.library.toStdString(), ids, why)) return "view.library is not a view node";
        const auto wanted = consumer(plugin.name);
        const auto name = ids.consumer.substr(0, ids.consumer.find(' '));
        if (name != plugin.name.toStdString()) return "view.library belongs to another plugin";
        if (ids.consumer != wanted) return QString::fromStdString("view.library is for" + ids.consumer.substr(name.size()) + ", not for" + IVX_VIEW_NODE(""));
        if (ids.runtime != rt::runtime_id()) return "view.library was built against another Theia runtime";
        return {};
    }

    void know(const PluginManifest& plugin) override {
        const std::lock_guard lock(mutex_);
        names_[plugin.id] = plugin.name.toStdString();
    }

    bool serve(QString* error) override {
        if (serving_) return true;
        // TIPC would share the calls out between two of us: so ask who is there first.
        if (rt::TipcClient other; other.connect(CorePort::kTipcType, CorePort::kTipcInstance, 100, 50)) {
            *error = "another IVI Core has the plugins' address";
            return false;
        }
        auto* bound = mux_.bind_node(node_, CorePort::kTipcType, CorePort::kTipcInstance);
        if (!bound) {
            *error = "TIPC gives no address here (is the kernel's module loaded?)";
            return false;
        }
        mux_.register_call<system_ivx_plugin_PluginAttach, system_ivx_plugin_PluginAttached>(bound, node_);
        auto* turned = dial ? mux_.bind_node(dials_, DialPort::kTipcType, DialPort::kTipcInstance) : nullptr;
        if (turned) mux_.register_cast<system_dials_DialMoved>(turned, dials_);
        else if (dial) std::fprintf(stderr, "TIPC gives the dials no address: they do nothing\n");
        mux_.start();
        node_.start();
        if (turned) dials_.start();
        turning_ = turned;
        serving_ = true;
        watch_ = std::make_unique<CarWatch>([this](CarState now) { if (car) car(now); });
        supervisor_ = std::make_unique<SupervisorWatch>([this](const auto& now) { if (processes) processes(now); });
        // The process's own: a view node's ends with it, and a process that has joined a
        // group and says nothing is stopped by the supervisor.
        beat_ = std::make_unique<rt::HeartbeatPublisher>(CorePort::kNodeName);
        if (beat_->open()) beat_->start(1000);
        return true;
    }

    void restart(uint32_t id) override {
        if (supervisor_) supervisor_->start(id);
    }

    std::unique_ptr<View> load(const PluginManifest& plugin, ViewLink* link, QString* error) override {
        if (!serving_) {
            *error = "IVI Core has no address for plugins";
            return nullptr;
        }
        std::string why;
        auto library = rt::NodeLibrary::open(plugin.library.toStdString(), plugin.id, link, consumer(plugin.name), why);
        if (!library) {
            *error = QString::fromStdString(why);
            return nullptr;
        }
        struct Loaded : View {
            std::unique_ptr<rt::NodeLibrary> library;
        };
        auto out = std::make_unique<Loaded>();
        out->library = std::move(library);
        return out;
    }

private:
    rt::TimerService timers_;
    rt::TipcMux mux_;
    CorePort node_;
    DialPort dials_;
    std::unique_ptr<rt::HeartbeatPublisher> beat_;
    std::unique_ptr<CarWatch> watch_;
    std::unique_ptr<SupervisorWatch> supervisor_;
    std::mutex mutex_;
    std::map<uint32_t, std::string> names_;  // the installed plugins that are nodes
    bool serving_ = false, turning_ = false;
};

}  // namespace

std::unique_ptr<PluginNodes> makePluginNodes() { return std::make_unique<CoreNode>(); }

}  // namespace ivx
