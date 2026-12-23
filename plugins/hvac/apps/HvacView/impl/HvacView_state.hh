#pragma once
#include "lib/HvacView_netgraph.hh"
#include "system/hvac/hvac.pb.h"

#include "View.h"

namespace system_hvac {

struct HvacInView {
    using Ref = netgraph::HvacPluginRef;
    using State = system_hvac_HvacState;
    using Tell = std::function<void(const State&)>;

    static std::optional<State> read(Ref& plugin);
    static QVariantMap map(const State& s);
    static std::optional<QVariantMap> act(Ref& plugin, const ivx::ViewCall& call, const Tell& tell);
};

struct HvacViewState {
    ivx::View<HvacInView> view;
};

}  // namespace system_hvac
