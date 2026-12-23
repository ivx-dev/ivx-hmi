// The plugin's process. WRITE-ONCE, yours: the declarations are in lib/WebRadioPlugin.hh.
#include "lib/WebRadioPlugin.hh"
#include "TimerService.hh"

#include <cstring>
#include <string>

namespace system_web_radio {

void WebRadioPlugin::init(WebRadioPluginState&) {
    // Who listens. A view that is loaded joins, one that is unloaded leaves, a process that
    // dies is taken out by the supervisor.
    pg_watch<WebRadioEvent>([this] {
        log().info("listeners: " + std::to_string(pg_members<WebRadioEvent>().size()));
    });
    ::theia::runtime::post_info(*this, "tick");
}

void WebRadioPlugin::handle_info(const char* info, WebRadioPluginState& s) {
    if (std::strcmp(info, "tick") != 0) return;
    if (!pg_members<WebRadioEvent>().empty()) {
        WebRadioEvent e{};
        e.seq = ++s.sent;
        broadcast_events_event(e);
    }
    ::theia::runtime::process_timers().send_after(500, *this, "tick");
}

WebRadioStatus WebRadioPlugin::handle_call(const WebRadioStatusReq&, WebRadioPluginState& s) {
    WebRadioStatus r{};
    r.sent = s.sent;
    r.listeners = static_cast<uint32_t>(pg_members<WebRadioEvent>().size());
    return r;
}

}  // namespace system_web_radio
