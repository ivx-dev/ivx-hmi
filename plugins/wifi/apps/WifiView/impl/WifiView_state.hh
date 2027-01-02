#pragma once
#include "lib/WifiView_netgraph.hh"
#include "system/wifi/wifi.pb.h"

#include "View.h"

namespace system_wifi {

struct WifiInView {
    using Ref = netgraph::WifiPluginRef;
    using State = system_wifi_WifiState;
    using Tell = std::function<void(const State&)>;

    static std::optional<State> read(Ref& plugin);
    static QVariantMap map(const State& s);
    static std::optional<QVariantMap> act(Ref& plugin, const ivx::ViewCall& call, const Tell& tell);
};

struct WifiViewState {
    ivx::View<WifiInView> view;
};

}  // namespace system_wifi
