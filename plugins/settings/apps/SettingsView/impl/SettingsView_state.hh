#pragma once
#include "lib/SettingsView_netgraph.hh"

#include "PageView.h"

namespace system_nina_settings {

struct SettingsViewState {
    ivx::PageView<netgraph::SettingsPluginRef> view;
};

}  // namespace system_nina_settings
