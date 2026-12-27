#pragma once

#include <cstdint>
#include <functional>

#include "system/ivi_core/ivi_core.pb.h"

namespace system_ivi_core {
struct CorePortState {
    // True: a plugin of this id and name is installed. The start is taken note of, and why Nina does not
    // take it (empty: she does, or has not said).
    std::function<bool(uint32_t id, const char* name, const char* start, const char* nina)> attach;
    // For the Plugins card of the settings page.
    std::function<system_ivi_core_CarPlugins()> plugins;
    std::function<bool(const char* name, bool configure)> plugin;  // else: restart. False: there is none of that name
    // The installer's, for one plugin while all runs on (IVX-HMI-LIVE). It comes back when that is done, or refused.
    std::function<system_ivi_core_CarPluginAnswer(const char* what, const char* name)> live;
    std::function<system_ivi_core_CarMarket()> market;
    std::function<system_ivi_core_CarPluginAnswer(const char* what, const char* name)> change;
    // The development door's (market/README.md): a second marketplace's address; empty: none. Set only with IVX_MARKET_DEV_SOURCE.
    std::function<system_ivi_core_CarPluginAnswer(const char* server)> source;
};
}  // namespace system_ivi_core
