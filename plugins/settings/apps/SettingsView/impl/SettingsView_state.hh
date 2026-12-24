#pragma once
#include "lib/SettingsView_netgraph.hh"

#include "CarPluginsCard.h"

namespace system_nina_settings {

struct SettingsViewState {
    ivx::PageView<netgraph::SettingsPluginRef, ivx::CarPluginsCard<netgraph::SettingsPluginRef>> view;
};

}  // namespace system_nina_settings
