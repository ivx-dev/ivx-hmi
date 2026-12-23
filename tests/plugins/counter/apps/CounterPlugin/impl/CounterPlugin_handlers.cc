#include "lib/CounterPlugin.hh"

#include "lib/ivx_plugin_codecs.hh"

#include <algorithm>
#include <string_view>

namespace system_counter {
namespace {

template <class M> void stamp(M& m, const CounterPluginState& s) {
    m.has_stamp = true;
    ivx::plugin::settings::put(m.stamp.start, s.start);
    m.stamp.revision = s.revision;
}

CounterState whole(const CounterPluginState& s) {
    CounterState m{};
    stamp(m, s);
    m.count = s.count;
    return m;
}

CounterSettingsNow set(const CounterPluginState& s) {
    CounterSettingsNow m{};
    stamp(m, s);
    s.settings->tell(m);
    return m;
}

}  // namespace

void CounterPlugin::init(CounterPluginState& s) {
    s.start = ivx::plugin::newStart();
    s.settings = std::make_unique<ivx::plugin::Settings<CounterSettings>>("counter");
    for (const auto& line : s.settings->said()) ::theia::runtime::process_logger().warn(line);
    pg_watch<CounterState>([this] { ::theia::runtime::post_info(*this, "listeners"); });
    s.attach = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Core, ivx::plugin::Identity{tipc_instance(), "counter", s.start, "0.1.0", ""});
}

void CounterPlugin::handle_info(const char* info, CounterPluginState& s) {
    if (std::string_view(info) == "listeners") broadcast_events_counter_state(whole(s));
}

CounterState CounterPlugin::handle_call(const CounterNow&, CounterPluginState& s) { return whole(s); }

CounterAnswer CounterPlugin::handle_call(const CounterAdd& m, CounterPluginState& s) {
    const auto& set = s.settings->now();
    const uint32_t by = m.more * set.step;
    s.count = set.down ? s.count - std::min(by, s.count) : s.count + by;
    ++s.revision;
    CounterAnswer out{};
    out.reason = system_ivx_plugin::PLUGIN_OK;
    out.has_state = true;
    out.state = whole(s);
    broadcast_events_counter_state(out.state);
    return out;
}

CounterSettingsNow CounterPlugin::handle_call(const CounterSettingsGet&, CounterPluginState& s) { return set(s); }

CounterSettingsAnswer CounterPlugin::handle_call(const CounterSettingsSet& m, CounterPluginState& s) {
    using Set = ivx::plugin::Settings<CounterSettings>::Set;
    CounterSettingsAnswer out{};
    const auto done = m.has_settings ? s.settings->set(m.settings) : Set::Wrong;  // nothing said is not "all off"
    out.reason = done == Set::Done ? system_ivx_plugin::PLUGIN_OK : done == Set::Wrong ? system_ivx_plugin::PLUGIN_INVALID : system_ivx_plugin::PLUGIN_REFUSED;
    ivx::plugin::settings::put(out.wrong, s.settings->wrong());
    if (done == Set::Done) {
        ++s.revision;  // so that every panel reads them again
        broadcast_events_counter_state(whole(s));
    }
    out.has_now = true;
    out.now = set(s);
    return out;
}

}  // namespace system_counter
