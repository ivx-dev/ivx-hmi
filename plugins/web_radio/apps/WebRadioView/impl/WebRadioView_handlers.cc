// The node that another process loads. WRITE-ONCE, yours: the declarations are in
// lib/WebRadioView.hh, what happens at the load and the unload in WebRadioView_library.hh.
#include "lib/WebRadioView.hh"

#include <cstring>
#include <string>

namespace system_web_radio {

namespace rt = ::theia::runtime;

void WebRadioView::init(WebRadioViewState&) {
    pg_join<WebRadioEvent>();
}

void WebRadioView::handle_cast(const WebRadioEvent& e, WebRadioViewState& s) {
    if (!s.plugin) {
        s.plugin = std::make_unique<netgraph::WebRadioPluginRef>();
        if (!s.plugin->connect_instance(tipc_instance(), 1000)) { s.plugin.reset(); return; }
        s.plugin->monitor(*this);
    }
    auto r = rt::call<WebRadioStatus>(*s.plugin, WebRadioStatusReq{}, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return;
    log().info("event " + std::to_string(e.seq) + "; the plugin says: sent " +
               std::to_string(r.reply.sent) + ", listeners " + std::to_string(r.reply.listeners));
}

void WebRadioView::handle_info(const char* info, WebRadioViewState& s) {
    if (std::strncmp(info, "down:", 5) == 0) {      // the plugin's process went away
        log().info("the plugin is gone");
        s.plugin.reset();
    }
}

}  // namespace system_web_radio
