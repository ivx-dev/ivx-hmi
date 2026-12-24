// What happens when IVI Core loads the test_air's view and when it unloads it.
#pragma once

#include "ViewLink.h"

#define THEIA_CONSUMER_ID IVX_VIEW_NODE("test-air")

namespace system_test_air {

// `host` is Core's ViewLink. The node has its address and has not started.
inline void* node_loaded(TestAirView& node, void* host) { return node.state().view.loaded(node, host); }

// The node has stopped: no handler runs any more.
inline void node_unloading(TestAirView& node, void* /*user*/) { node.state().view.unloading(); }

}  // namespace system_test_air
