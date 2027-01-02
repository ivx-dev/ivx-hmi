#pragma once
#include "lib/RoutinesView_netgraph.hh"
#include "system/nina_routines/nina_routines.pb.h"

#include "View.h"

namespace system_nina_routines {

struct RoutinesInView {
    using Ref = netgraph::RoutinesPluginRef;
    using State = system_nina_routines_RoutinesState;
    using Tell = std::function<void(const State&)>;

    static std::optional<State> read(Ref& plugin);
    static QVariantMap map(const State& s);
    static std::optional<QVariantMap> act(Ref& plugin, const ivx::ViewCall& call, const Tell& tell);
};

struct RoutinesViewState {
    ivx::View<RoutinesInView> view;
};

}  // namespace system_nina_routines
