#include "lib/CounterPlugin.hh"

#include <cstdlib>
#include <string_view>

namespace system_counter {
namespace {

CounterState whole(const CounterPluginState& s) {
    CounterState m{};
    m.has_stamp = true;
    m.stamp.start[s.start.copy(m.stamp.start, sizeof m.stamp.start - 1)] = '\0';
    m.stamp.revision = s.revision;
    m.count = s.count;
    return m;
}

}  // namespace

void CounterPlugin::init(CounterPluginState& s) {
    s.start = ivx::plugin::newStart();
    pg_watch<CounterState>([this] { ::theia::runtime::post_info(*this, "listeners"); });
    // The test's fault: a plugin that never says that it is there.
    if (!std::getenv("COUNTER_NEVER_ATTACHES"))
        s.attach = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Identity{tipc_instance(), "counter", s.start, "0.1.0", ""});
}

void CounterPlugin::handle_info(const char* info, CounterPluginState& s) {
    if (std::string_view(info) == "listeners") broadcast_events_counter_state(whole(s));
}

CounterState CounterPlugin::handle_call(const CounterNow&, CounterPluginState& s) { return whole(s); }

CounterAnswer CounterPlugin::handle_call(const CounterAdd& m, CounterPluginState& s) {
    s.count += m.more;
    ++s.revision;
    CounterAnswer out{};
    out.reason = system_ivx_plugin_PluginReason_PluginReason_PLUGIN_OK;
    out.has_state = true;
    out.state = whole(s);
    broadcast_events_counter_state(out.state);
    return out;
}

}  // namespace system_counter
