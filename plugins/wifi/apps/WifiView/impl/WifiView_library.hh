// What happens when IVI Core loads the wifi's view and when it unloads it.
#pragma once

#include "ViewLink.h"

#define THEIA_CONSUMER_ID IVX_VIEW_NODE("wifi")

namespace system_wifi {

// `host` is Core's ViewLink. The node has its address and has not started.
inline void* node_loaded(WifiView& node, void* host) { return node.state().view.loaded(node, host); }

// The node has stopped: no handler runs any more.
inline void node_unloading(WifiView& node, void* /*user*/) { node.state().view.unloading(); }

}  // namespace system_wifi
