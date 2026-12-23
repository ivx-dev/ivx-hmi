#include "lib/@CLS@Plugin.hh"

#include "lib/ivx_plugin_codecs.hh"

#include <algorithm>
#include <string_view>

namespace system_@NAME@ {
namespace {

template <class M> void stamp(M& m, const @CLS@PluginState& s) {
    m.has_stamp = true;
    ivx::plugin::settings::put(m.stamp.start, s.start);
    m.stamp.revision = s.revision;
}

@CLS@State whole(const @CLS@PluginState& s) {
    @CLS@State m{};
    stamp(m, s);
    m.count = s.count;
    return m;
}

@CLS@SettingsNow set(const @CLS@PluginState& s) {
    @CLS@SettingsNow m{};
    stamp(m, s);
    s.settings->tell(m);
    return m;
}

}  // namespace

void @CLS@Plugin::init(@CLS@PluginState& s) {
    s.start = ivx::plugin::newStart();
    s.settings = std::make_unique<ivx::plugin::Settings<@CLS@Settings>>("@PACKAGE@");
    for (const auto& line : s.settings->said()) ::theia::runtime::process_logger().warn(line);
    pg_watch<@CLS@State>([this] { ::theia::runtime::post_info(*this, "listeners"); });
    s.attach = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Core, ivx::plugin::Identity{tipc_instance(), "@PACKAGE@", s.start, "0.1.0", ""});
}

void @CLS@Plugin::handle_info(const char* info, @CLS@PluginState& s) {
    if (std::string_view(info) == "listeners") broadcast_events_@NAME@_state(whole(s));
}

@CLS@State @CLS@Plugin::handle_call(const @CLS@Now&, @CLS@PluginState& s) { return whole(s); }

@CLS@Answer @CLS@Plugin::handle_call(const @CLS@Add& m, @CLS@PluginState& s) {
    const auto& set = s.settings->now();
    const uint32_t by = m.more * set.step;
    s.count = set.down ? s.count - std::min(by, s.count) : s.count + by;
    ++s.revision;
    @CLS@Answer out{};
    out.reason = system_ivx_plugin::PLUGIN_OK;
    out.has_state = true;
    out.state = whole(s);
    broadcast_events_@NAME@_state(out.state);
    return out;
}

@CLS@SettingsNow @CLS@Plugin::handle_call(const @CLS@SettingsGet&, @CLS@PluginState& s) { return set(s); }

@CLS@SettingsAnswer @CLS@Plugin::handle_call(const @CLS@SettingsSet& m, @CLS@PluginState& s) {
    using Set = ivx::plugin::Settings<@CLS@Settings>::Set;
    @CLS@SettingsAnswer out{};
    const auto done = m.has_settings ? s.settings->set(m.settings) : Set::Wrong;  // nothing said is not "all off"
    out.reason = done == Set::Done ? system_ivx_plugin::PLUGIN_OK : done == Set::Wrong ? system_ivx_plugin::PLUGIN_INVALID : system_ivx_plugin::PLUGIN_REFUSED;
    ivx::plugin::settings::put(out.wrong, s.settings->wrong());
    if (done == Set::Done) {
        ++s.revision;  // so that every panel reads them again
        broadcast_events_@NAME@_state(whole(s));
    }
    out.has_now = true;
    out.now = set(s);
    return out;
}

}  // namespace system_@NAME@
