// The presenter's handlers (system.wifi): the model's operations, answered from impl/Wifi. Apache-2.0.
#include "lib/WifiPlugin.hh"

#include "lib/ivx_plugin_codecs.hh"
#include "Tracer.hh"

#include <cstring>
#include <string_view>

namespace system_wifi {
namespace {

WifiState whole(const WifiPluginState& s) {
    WifiState m = s.wifi->state();
    m.has_stamp = true;
    std::memcpy(m.stamp.start, s.start.c_str(), std::min(s.start.size() + 1, sizeof m.stamp.start - 1));
    m.stamp.revision = s.revision;
    return m;
}

using Problem = ::wifi::Wifi::Problem;

WifiAnswer answer(const WifiPluginState& s, Problem problem) {
    WifiAnswer out{};
    out.reason = problem == system_wifi_WifiProblem_WifiProblem_WIFI_PROBLEM_NONE ? system_ivx_plugin::PLUGIN_OK
                 : problem == system_wifi_WifiProblem_WifiProblem_WIFI_PASSWORD_LENGTH ? system_ivx_plugin::PLUGIN_INVALID
                                                                          : system_ivx_plugin::PLUGIN_REFUSED;
    out.problem = problem;
    out.has_state = true;
    out.state = whole(s);
    return out;
}

// The one copy of a passphrase that goes on; the message's own bytes are wiped (the request is not const where it was made).
template <class M> std::shared_ptr<::wifi::Secret> taken(const M& m) {
    auto secret = std::make_shared<::wifi::Secret>();
    secret->set(m.passphrase);
    explicit_bzero(const_cast<char*>(m.passphrase), sizeof m.passphrase);
    return secret;
}

}  // namespace

void WifiPlugin::init(WifiPluginState& s) {
    // Theia's tracing, when somebody switches it on, records the bytes of every message of a node, and WifiConnect and WifiJoin have a
    // passphrase in them: this node sends no trace records.
    ::theia::runtime::tracer_for(kNodeName).set_reporting(false);
    s.start = ivx::plugin::newStart();
    s.wifi = std::make_unique<::wifi::Wifi>("system", [this] { ::theia::runtime::post_info(*this, "changed"); });
    pg_watch<WifiState>([this] { ::theia::runtime::post_info(*this, "listeners"); });
    s.attach = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Core, ivx::plugin::Identity{tipc_instance(), "wifi", s.start, "0.1.0", ""});
    s.wifi->start();
}

void WifiPlugin::handle_info(const char* info, WifiPluginState& s) {
    const std::string_view what(info);
    if (what == "changed") ++s.revision;
    if (what == "changed" || what == "listeners") broadcast_events_wifi_state(whole(s));
}

WifiState WifiPlugin::handle_call(const WifiNow&, WifiPluginState& s) { return whole(s); }
WifiAnswer WifiPlugin::handle_call(const WifiPower& m, WifiPluginState& s) { return answer(s, s.wifi->power(m.on)); }
WifiAnswer WifiPlugin::handle_call(const WifiScan&, WifiPluginState& s) { return answer(s, s.wifi->scan()); }
WifiAnswer WifiPlugin::handle_call(const WifiConnect& m, WifiPluginState& s) { return answer(s, s.wifi->connect(m.network, taken(m))); }
WifiAnswer WifiPlugin::handle_call(const WifiJoin& m, WifiPluginState& s) {
    const auto secret = taken(m);
    return answer(s, m.name[0] ? s.wifi->join(m.name, secret) : system_wifi_WifiProblem_WifiProblem_WIFI_NOT_FOUND);
}
WifiAnswer WifiPlugin::handle_call(const WifiDisconnect& m, WifiPluginState& s) { return answer(s, s.wifi->disconnect(m.network)); }
WifiAnswer WifiPlugin::handle_call(const WifiForget& m, WifiPluginState& s) { return answer(s, s.wifi->forget(m.network)); }

}  // namespace system_wifi
