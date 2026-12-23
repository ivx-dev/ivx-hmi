// State of WebRadioView. WRITE-ONCE, yours.
#pragma once
#include "lib/WebRadioView_netgraph.hh"

#include <memory>

namespace system_web_radio {

struct WebRadioViewState {
    std::unique_ptr<netgraph::WebRadioPluginRef> plugin;    // set while connected
};

}  // namespace system_web_radio
