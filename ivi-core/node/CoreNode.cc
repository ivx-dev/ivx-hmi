#include "PluginNodes.h"
#include "IvxLog.h"
#include "CarWatch.h"
#include "Hearing.h"
#include "Marketplace.h"
#include "SupervisorWatch.h"

#include "system/ivx_plugin/ivx_plugin.pb.h"  // the generated header names its types and does not include it
#include "lib/CorePort.hh"
#include "lib/DialPort.hh"
#include "lib/ScreenPlugin.hh"
#include "Attach.h"
#include "model.h"

#include "HeartbeatPublisher.hh"
#include "NodeLibrary.hh"
#include "TimerService.hh"
#include "TipcMux.hh"

#include <QJsonArray>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <future>
#include <map>
#include <mutex>
#include <optional>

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

static CarPluginAnswer asked(bool known) {
    CarPluginAnswer out{};
    out.reason = known ? system_ivx_plugin_PluginReason_PluginReason_PLUGIN_OK : system_ivx_plugin_PluginReason_PluginReason_PLUGIN_NO_SUCH;
    return out;
}
CarPlugins CorePort::handle_call(const CarPluginsNow&, CorePortState& s) { return s.plugins(); }
CarPluginAnswer CorePort::handle_call(const CarPluginRestart& m, CorePortState& s) { return asked(s.plugin(m.name, false)); }
CarPluginAnswer CorePort::handle_call(const CarPluginConfigure& m, CorePortState& s) { return asked(s.plugin(m.name, true)); }
// The installer's word (ivx-plugins), or a person's from the Plugins card, which goes to ivx-plugind as the other changes do.
CarPluginAnswer CorePort::handle_call(const CarPluginLive& m, CorePortState& s) {
    if (!std::strcmp(m.what, "switch_on")) return s.change("on", m.name);
    if (!std::strcmp(m.what, "switch_off")) return s.change("off", m.name);
    return s.live(m.what, m.name);
}
CarMarket CorePort::handle_call(const CarMarketNow&, CorePortState& s) { return s.market(); }
CarPluginAnswer CorePort::handle_call(const CarPluginInstall& m, CorePortState& s) { return s.change("install", m.name); }
CarPluginAnswer CorePort::handle_call(const CarPluginRemove& m, CorePortState& s) { return s.change("remove", m.name); }
CarPluginAnswer CorePort::handle_call(const CarMarketRefresh&, CorePortState& s) { return s.change("refresh", ""); }
#ifdef IVX_MARKET_DEV_SOURCE
// DEVELOPMENT DOOR. A second marketplace typed in Settings is a tool for an attacker who reaches the screen or the shell's socket: it
// points the car at a server of their choosing. It is safe only while every package must still be signed by the fleet's release key.
// Remove the request, the stored file and the Settings path before any car goes to a person (owner, 27 Dec 2026).
CarPluginAnswer CorePort::handle_call(const CarMarketSource& m, CorePortState& s) { return s.source(m.server); }
#endif

}  // namespace system_ivi_core

namespace system_dials {

void DialPort::init(DialPortState&) {}
void DialPort::handle_info(const char*, DialPortState&) {}
void DialPort::handle_cast(const DialMoved& m, DialPortState& s) { s.moved(m.move); }

}  // namespace system_dials

namespace system_screen {

void ScreenPlugin::init(ScreenPluginState&) {}
void ScreenPlugin::handle_info(const char*, ScreenPluginState&) {}
ScreenState ScreenPlugin::handle_call(const ScreenNow&, ScreenPluginState& s) { return s.now(); }
ScreenAnswer ScreenPlugin::handle_call(const ScreenShow& m, ScreenPluginState& s) { return s.ask({ivx::Screen::Wish::Show, QString::fromUtf8(m.app)}); }
ScreenAnswer ScreenPlugin::handle_call(const ScreenFold&, ScreenPluginState& s) { return s.ask({ivx::Screen::Wish::Fold}); }
ScreenAnswer ScreenPlugin::handle_call(const ScreenSize& m, ScreenPluginState& s) { return s.ask({m.larger ? ivx::Screen::Wish::Larger : ivx::Screen::Wish::Smaller}); }
ScreenAnswer ScreenPlugin::handle_call(const ScreenAttend& m, ScreenPluginState& s) {
    return s.ask({ivx::Screen::Wish::Attend, QString::fromUtf8(m.app), QString::fromUtf8(m.view), QString::fromUtf8(m.cause), m.spoken_ms});
}

}  // namespace system_screen

namespace ivx {
namespace {

namespace rt = ::theia::runtime;
using system_ivi_core::CorePort;
using system_dials::DialPort;
using system_screen::ScreenPlugin;

template <size_t N> void put(char (&to)[N], const QString& from) {
    auto text = from.toUtf8();
    size_t n = std::min(size_t(text.size()), N - 1);
    while (n && n < size_t(text.size()) && (text[qsizetype(n)] & 0xC0) == 0x80) --n;  // never half a character
    to[text.toStdString().copy(to, n)] = '\0';
}

std::string consumer(const QString& name) { return name.toStdString() + IVX_VIEW_NODE(""); }

// What ivx-plugind said of a change: taken (it is at it, or done), or refused and why. None: there is no marketplace.
system_ivi_core_CarPluginAnswer answered(const std::optional<QJsonObject>& answer) {
    system_ivi_core_CarPluginAnswer out{};
    const bool taken = answer && (answer->isEmpty() || (*answer)["done"].toBool());
    out.reason = taken ? system_ivx_plugin_PluginReason_PluginReason_PLUGIN_OK : system_ivx_plugin_PluginReason_PluginReason_PLUGIN_REFUSED;
    if (!taken) put(out.said, answer ? (*answer)["said"].toString() : QStringLiteral("this car has no marketplace"));
    return out;
}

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
        node_.state().plugins = [this] {
            const std::lock_guard lock(mutex_);
            system_ivi_core_CarPlugins m{};
            for (const auto& p : plugins_) {
                if (m.plugins_count == std::size(m.plugins)) break;
                auto& to = m.plugins[m.plugins_count++];
                put(to.name, p.name);
                put(to.version, p.version);
                put(to.category, p.category);
                put(to.about, p.about);
                put(to.state, p.state);
                put(to.why, p.why);
                to.process = p.process;
                to.settings = p.settings;
                to.removable = p.removable;
            }
            return m;
        };
        node_.state().plugin = [this](const char* name, bool configure) {
            const auto id = QString::fromUtf8(name);
            {
                const std::lock_guard lock(mutex_);
                const auto at = std::find_if(plugins_.begin(), plugins_.end(), [&](const auto& p) { return p.name == id; });
                if (at == plugins_.end() || !(configure ? at->settings : at->process)) return false;
            }
            if (pluginAsked) pluginAsked(id, configure);
            return true;
        };
        // On the node's thread, which waits for the Qt thread. That never waits for this one while it runs: only for a view's own.
        node_.state().live = [this](const char* what, const char* name) {
            system_ivi_core_CarPluginAnswer out{};
            const auto from = std::chrono::steady_clock::now();
            const auto told = std::make_shared<std::promise<std::pair<QString, bool>>>();
            auto answer = told->get_future();
            if (live) live(QString::fromUtf8(what), QString::fromUtf8(name), [told](const QString& why, bool anew) { told->set_value({why, anew}); });
            const bool came = live && answer.wait_for(std::chrono::seconds(10)) == std::future_status::ready;
            const auto [why, anew] = came ? answer.get() : std::pair(QStringLiteral("the System UI did not say in time that it is done"), false);
            out.anew = anew;
            out.reason = why.isEmpty() ? system_ivx_plugin_PluginReason_PluginReason_PLUGIN_OK : system_ivx_plugin_PluginReason_PluginReason_PLUGIN_REFUSED;
            put(out.said, why);
            // How long this node's thread was held: no other question to it is answered meanwhile.
            ivx::log::say(ivx::log::Info, "plugin %s: %s, %lld ms%s%s\n", name, what,
                         static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - from).count()),
                         why.isEmpty() ? "" : ": ", out.said);
            return out;
        };
        node_.state().market = [this] {
            system_ivi_core_CarMarket m{};
            m.has_doing = m.has_last = true;
            const auto now = askMarket({{"do", "now"}}, 2000);
#ifdef IVX_MARKET_DEV_SOURCE  // the development door's, as ivx-plugind tells it: there only where it has the door
            if (now && now->contains("source")) {
                const auto second = (*now)["source"].toObject();
                m.has_source = true;
                put(m.source.server, second["server"].toString());
                m.source.number = uint64_t(second["number"].toInteger());
                m.source.valid = second["valid"].toBool();
            }
#endif
            m.there = now && (*now)["there"].toBool();
            if (!m.there) return m;
            m.valid = (*now)["valid"].toBool();
            const auto did = [&](system_ivi_core_CarMarketDid& to, const char* key) {
                const auto from = (*now)[key].toObject();
                put(to.what, from["what"].toString());
                put(to.name, from["name"].toString());
                to.done = from["done"].toBool();
                put(to.said, from["said"].toString());
            };
            std::map<QString, QByteArray> pictures;
            std::map<QString, QString> titles;
            for (const auto one : (*now)["plugins"].toArray()) {
                const auto p = one.toObject();
                if (p.contains("avatar")) pictures[p["name"].toString()] = QByteArray::fromBase64(p["avatar"].toString().toLatin1());
                if (p.contains("title")) titles[p["name"].toString()] = p["title"].toString();
            }
            {
                const std::lock_guard lock(mutex_);
                pictures_ = std::move(pictures);
                titles_ = std::move(titles);
            }
            did(m.doing, "doing");
            did(m.last, "last");
            for (const auto one : (*now)["plugins"].toArray()) {
                const auto p = one.toObject();
                if (p["version"].toString().isEmpty() || m.offers_count == std::size(m.offers)) continue;  // none is for this car
                auto& to = m.offers[m.offers_count++];
                put(to.name, p["name"].toString());
                put(to.category, p["category"].toString());
                put(to.about, p["about"].toString());
                put(to.version, p["version"].toString());
            }
            return m;
        };
        // What is refused is refused at once; what is not goes on, and `last` says what came of it.
        node_.state().change = [](const char* what, const char* name) {
            QJsonObject request{{"do", what}};
            if (*name) request["name"] = QString::fromUtf8(name);
            return answered(askMarket(request, 500));
        };
#ifdef IVX_MARKET_DEV_SOURCE
        node_.state().source = [](const char* server) { return answered(askMarket({{"do", "source"}, {"server", QString::fromUtf8(server)}}, 500)); };
#endif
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
        screen_.state().now = [this] {
            const std::lock_guard lock(mutex_);
            return wire(stands_);
        };
        screen_.state().ask = [this](const Screen::Wish& wish) { return ask(wish); };
    }
    ~CoreNode() override {
        nina_.reset();
        supervisor_.reset();
        watch_.reset();
        beat_.reset();
        if (hearing_) hearing_->quit();
        mux_.stop();
        hearing_.reset();
        if (turning_) dials_.stop("end");
        if (showing_) screen_.stop("end");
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
        if (plugin.own) {  // there is one node of ours for Nina
            if (plugin.id == ScreenPlugin::kTipcInstance && plugin.name == "screen") version_ = plugin.version.toStdString();
            return;
        }
        names_[plugin.id] = plugin.name.toStdString();
    }

    void forget(const PluginManifest& plugin) override {
        const std::lock_guard lock(mutex_);
        names_.erase(plugin.id);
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
        mux_.register_call<system_ivi_core_CarPluginsNow, system_ivi_core_CarPlugins>(bound, node_);
        mux_.register_call<system_ivi_core_CarPluginRestart, system_ivi_core_CarPluginAnswer>(bound, node_);
        mux_.register_call<system_ivi_core_CarPluginConfigure, system_ivi_core_CarPluginAnswer>(bound, node_);
        mux_.register_call<system_ivi_core_CarPluginLive, system_ivi_core_CarPluginAnswer>(bound, node_);
        mux_.register_call<system_ivi_core_CarMarketNow, system_ivi_core_CarMarket>(bound, node_);
        mux_.register_call<system_ivi_core_CarPluginInstall, system_ivi_core_CarPluginAnswer>(bound, node_);
        mux_.register_call<system_ivi_core_CarPluginRemove, system_ivi_core_CarPluginAnswer>(bound, node_);
        mux_.register_call<system_ivi_core_CarMarketRefresh, system_ivi_core_CarPluginAnswer>(bound, node_);
#ifdef IVX_MARKET_DEV_SOURCE
        mux_.register_call<system_ivi_core_CarMarketSource, system_ivi_core_CarPluginAnswer>(bound, node_);
#endif
        auto* turned = dial ? mux_.bind_node(dials_, DialPort::kTipcType, DialPort::kTipcInstance) : nullptr;
        if (turned) mux_.register_cast<system_dials_DialMoved>(turned, dials_);
        else if (dial) ivx::log::say(ivx::log::Warn, "TIPC gives the dials no address: they do nothing\n");
        auto* shown = asked && version_ ? mux_.bind_node(screen_, ScreenPlugin::kTipcType, ScreenPlugin::kTipcInstance) : nullptr;
        if (shown) {
            using namespace system_screen;
            mux_.register_call<system_screen_ScreenNow, system_screen_ScreenState>(shown, screen_);
            mux_.register_call<system_screen_ScreenShow, system_screen_ScreenAnswer>(shown, screen_);
            mux_.register_call<system_screen_ScreenFold, system_screen_ScreenAnswer>(shown, screen_);
            mux_.register_call<system_screen_ScreenSize, system_screen_ScreenAnswer>(shown, screen_);
            mux_.register_call<system_screen_ScreenAttend, system_screen_ScreenAnswer>(shown, screen_);
        } else if (version_) {
            ivx::log::say(ivx::log::Warn, "TIPC gives the screen no address: Nina shows nothing\n");
        }
        if (dictated && dictation) hearing_ = std::make_unique<HearingLink>(mux_, dictated, dictation);
        mux_.start();
        node_.start();
        if (hearing_) hearing_->start();
        if (shown) screen_.start();
        showing_ = shown;
        if (turned) dials_.start();
        turning_ = turned;
        serving_ = true;
        watch_ = std::make_unique<CarWatch>([this](CarState now) { if (car) car(now); });
        supervisor_ = std::make_unique<SupervisorWatch>([this](const auto& now) { if (processes) processes(now); });
        // The process's own: a view node's ends with it, and a process that has joined a
        // group and says nothing is stopped by the supervisor.
        beat_ = std::make_unique<rt::HeartbeatPublisher>(CorePort::kNodeName);
        if (beat_->open()) beat_->start(1000);
        if (shown) {
            start_ = plugin::newStart();
            nina_ = std::make_unique<plugin::Attach>(plugin::Peer::Nina, plugin::Identity{ScreenPlugin::kTipcInstance, "screen", start_, *version_, plugin::Model});
        }
        return true;
    }

    void hear(Hearing wanted) override {
        if (hearing_) hearing_->ask(wanted);
    }

    void restart(uint32_t id) override {
        if (supervisor_) supervisor_->start(id);
    }

    void plugins(const std::vector<CarPlugin>& now) override {
        std::vector<QString> off;
        for (const auto& p : now)
            if (p.state == "off") off.push_back(p.name);
        uint64_t revision = 0;
        {
            const std::lock_guard lock(mutex_);
            plugins_ = now;
            if (std::exchange(off_, off) != off) revision = ++revision_;
        }
        if (nina_ && revision) nina_->changed(revision);  // she asks CarPluginsNow, and what is off is off for her too
    }

    QByteArray offered(const QString& name) const override {
        const std::lock_guard lock(mutex_);
        const auto at = pictures_.find(name);
        return at == pictures_.end() ? QByteArray() : at->second;
    }

    QString titled(const QString& name) const override {
        const std::lock_guard lock(mutex_);
        const auto at = titles_.find(name);
        return at == titles_.end() ? QString() : at->second;
    }

    void screen(const Screen& now) override {
        uint64_t revision;
        {
            const std::lock_guard lock(mutex_);
            stands_ = now;
            revision = ++revision_;
        }
        if (nina_) nina_->changed(revision);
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
    // With mutex_ held.
    system_screen_ScreenState wire(const Screen& now) const {
        system_screen_ScreenState m{};
        m.has_stamp = true;
        put(m.stamp.start, QString::fromStdString(start_));
        m.stamp.revision = revision_;
        m.home = now.home;
        for (const auto& app : now.apps) {
            if (m.apps_count == std::size(m.apps)) break;
            auto& to = m.apps[m.apps_count++];
            put(to.app, app.id);
            put(to.name, app.name);
            to.place = system_screen_ScreenPlace(int(app.place));
        }
        return m;
    }
    // On the node's thread. The Qt thread has its own limit, below ours, and may be waiting for this one to end.
    system_screen_ScreenAnswer ask(const Screen::Wish& wish) {
        using Told = std::pair<Screen::Outcome, Screen>;
        const auto told = std::make_shared<std::promise<Told>>();
        auto answer = told->get_future();
        asked(wish, [told](Screen::Outcome outcome, const Screen& after) { told->set_value({outcome, after}); });
        system_screen_ScreenAnswer m{};
        m.has_state = true;
        const bool came = answer.wait_for(std::chrono::milliseconds(1800)) == std::future_status::ready;
        const auto [outcome, after] = came ? answer.get() : Told{Screen::Outcome::NotSeen, {}};
        m.outcome = system_screen_ScreenOutcome(int(outcome) + 1);
        m.reason = outcome == Screen::Outcome::Done        ? system_ivx_plugin_PluginReason_PluginReason_PLUGIN_OK
                   : outcome == Screen::Outcome::NoSuchApp ? system_ivx_plugin_PluginReason_PluginReason_PLUGIN_NO_SUCH
                                                           : system_ivx_plugin_PluginReason_PluginReason_PLUGIN_REFUSED;
        const std::lock_guard lock(mutex_);
        m.state = wire(came ? after : stands_);
        return m;
    }
    static_assert(int(Screen::Place::Middle) == system_screen_ScreenPlace_ScreenPlace_SCREEN_MIDDLE);
    static_assert(int(Screen::Outcome::Stays) + 1 == system_screen_ScreenOutcome_ScreenOutcome_SCREEN_STAYS);

    rt::TimerService timers_;
    rt::TipcMux mux_;
    CorePort node_;
    DialPort dials_;
    ScreenPlugin screen_;
    std::unique_ptr<plugin::Attach> nina_;  // the screen's, to her
    std::unique_ptr<rt::HeartbeatPublisher> beat_;
    std::unique_ptr<CarWatch> watch_;
    std::unique_ptr<HearingLink> hearing_;
    std::unique_ptr<SupervisorWatch> supervisor_;
    mutable std::mutex mutex_;
    std::map<uint32_t, std::string> names_;  // the installed plugins that are nodes
    std::vector<CarPlugin> plugins_;
    std::map<QString, QByteArray> pictures_;  // of what the marketplace offers, as it was asked last
    std::vector<QString> off_;  // the names of those switched off
    std::map<QString, QString> titles_;       // and their names for a person
    std::optional<std::string> version_;     // of the plugin `screen`; none: it is not installed
    std::string start_;
    Screen stands_;
    uint64_t revision_ = 1;
    bool serving_ = false, turning_ = false, showing_ = false;
};

}  // namespace

std::unique_ptr<PluginNodes> makePluginNodes() { return std::make_unique<CoreNode>(); }

}  // namespace ivx
