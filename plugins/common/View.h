#pragma once

#include "ViewLink.h"

#include "GenServer.hh"
#include "MachineInstance.hh"
#include "PgClient.hh"
#include "TimerService.hh"
#include "TipcTopology.hh"
#include "lib/ivx_plugin_codecs.hh"

#include <algorithm>
#include <memory>
#include <optional>
#include <string_view>

namespace ivx {
namespace rt = ::theia::runtime;

// How the plugin's own service does; empty: not said, it needs none or has not tried yet.
inline QString word(system_ivx_plugin::PluginLink l) {
    using namespace system_ivx_plugin;
    switch (l) {
    case PLUGIN_LINK_WELL: return "well";
    case PLUGIN_LINK_UNSET: return "unset";
    case PLUGIN_LINK_UNSIGNED: return "unsigned";
    case PLUGIN_LINK_UNREACHABLE: return "unreachable";
    case PLUGIN_LINK_REFUSED: return "refused";
    default: return {};
    }
}

// What the view node of every plugin does: it takes the plugin's events, reads the
// state when a connection is made, and makes the person's calls. `Plugin` says how:
//
//   using Ref, State                      the plugin's node, its state message
//   static std::optional<State> read(Ref&)
//   static QVariantMap map(const State&)  what the QML reads; `active` and `link` of the stamp are put to it here
//   static std::optional<QVariantMap> act(Ref&, const ViewCall&, const Tell&)
//                                         none: no answer. A state in the answer is told
//
// It all runs on the node's thread, which may wait. A view node has no handler limit.
template <class Plugin> class View {
public:
    using Ref = typename Plugin::Ref;
    using State = typename Plugin::State;
    using Tell = std::function<void(const State&)>;

    // From node_loaded() and node_unloading().
    template <class Node> void* loaded(Node& node, void* host) {
        link_ = static_cast<ViewLink*>(host);
        link_->wake = [&node] { rt::post_info(node, "calls"); };
        return host;
    }
    void unloading() {
        link_->wake = {};
        plugin_.stop();
        ref_.reset();
    }

    template <class Node> void init(Node& node) {
        // The events come through a group that the supervisor keeps: joined when there
        // is one, and again when there is another.
        const uint32_t groups = rt::PgClient::kSupTipcType, keeper = rt::PgClient::sup_instance();
        plugin_.subscribe(groups, keeper, keeper);
        const uint32_t here = Ref::tipc_instance + rt::stack_instance_offset();
        plugin_.subscribe(Ref::tipc_type, here, here);
        plugin_.start([&node](const rt::TopologyEvent& e) {
            if (e.type == Ref::tipc_type) rt::post_info(node, e.present ? "there" : "gone");
            else if (e.present) rt::post_info(node, "groups");
        });
    }

    void event(const State& s) { tell(s, false); }

    template <class Node> void info(Node& node, std::string_view what) {
        if (what == "groups") {
            node.template pg_leave<State>();
            if (!node.template pg_join<State>().ok) rt::process_timers().send_after(Last, node, "groups");
            lose();  // read again: what changed before the join was told to nobody here
            reach(node);
        }
        if (what == "there" || what == "gone") {
            present_ = what == "there";
            lose();
            wait_ = First;
        }
        if (what == "there" || what == "retry") reach(node);
        if (what == "calls")
            for (ViewCall call; link_->next(&call);) make(node, call);
        if (what.substr(0, 5) == "down:") {
            lose();
            reach(node);
        }
    }

private:
    static constexpr int Connect = 500, First = 250, Last = 4000;

    template <class Node> bool reach(Node& node) {
        if (ref_) return true;
        if (!present_ || node.stopping()) return false;
        auto ref = std::make_unique<Ref>();
        if (ref->connect(Connect)) {
            if (const auto s = Plugin::read(*ref)) {
                ref_ = std::move(ref);
                ref_->monitor(node);
                wait_ = First;
                tell(*s, true);
                link_->reached(true);
                return true;
            }
        }
        again(node);
        return false;
    }
    template <class Node> void again(Node& node) {
        if (retrying_) rt::process_timers().cancel_timer(*retrying_);
        retrying_ = rt::process_timers().send_after(wait_, node, "retry");
        wait_ = std::min(wait_ * 2, Last);
    }
    template <class Node> void make(Node& node, const ViewCall& call) {
        std::optional<QVariantMap> answer;
        if (reach(node)) {
            answer = Plugin::act(*ref_, call, [this](const State& s) { event(s); });
            if (!answer) {  // it hangs, or it went away with the call
                lose();
                again(node);
            }
        }
        link_->answered(call.id, answer.has_value(), answer.value_or(QVariantMap()));
    }
    void tell(const State& s, bool read) {
        QVariantMap state = Plugin::map(s);
        state.insert("active", s.stamp.active);
        state.insert("link", word(s.stamp.link));
        link_->told(QString::fromUtf8(s.stamp.start), s.stamp.revision, state, read);
    }
    void lose() {
        ref_.reset();
        link_->reached(false);
    }

protected:
    ViewLink* link_ = nullptr;

private:
    rt::TipcTopology plugin_;
    std::unique_ptr<Ref> ref_;
    std::optional<rt::TimerRef> retrying_;
    bool present_ = false;
    int wait_ = First;
};

}  // namespace ivx
