#include "lib/@CLS@Plugin.hh"

#include "lib/ivx_plugin_codecs.hh"

#include <string_view>

namespace system_@NAME@ {
namespace {

@CLS@State whole(const @CLS@PluginState& s) {
    @CLS@State m{};
    m.has_stamp = true;
    m.stamp.start[s.start.copy(m.stamp.start, sizeof m.stamp.start - 1)] = '\0';
    m.stamp.revision = s.revision;
    m.count = s.count;
    return m;
}

}  // namespace

void @CLS@Plugin::init(@CLS@PluginState& s) {
    s.start = ivx::plugin::newStart();
    pg_watch<@CLS@State>([this] { ::theia::runtime::post_info(*this, "listeners"); });
    s.attach = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Core, ivx::plugin::Identity{tipc_instance(), "@PACKAGE@", s.start, "0.1.0", ""});
}

void @CLS@Plugin::handle_info(const char* info, @CLS@PluginState& s) {
    if (std::string_view(info) == "listeners") broadcast_events_@NAME@_state(whole(s));
}

@CLS@State @CLS@Plugin::handle_call(const @CLS@Now&, @CLS@PluginState& s) { return whole(s); }

@CLS@Answer @CLS@Plugin::handle_call(const @CLS@Add& m, @CLS@PluginState& s) {
    s.count += m.more;
    ++s.revision;
    @CLS@Answer out{};
    out.reason = system_ivx_plugin::PLUGIN_OK;
    out.has_state = true;
    out.state = whole(s);
    broadcast_events_@NAME@_state(out.state);
    return out;
}

}  // namespace system_@NAME@
