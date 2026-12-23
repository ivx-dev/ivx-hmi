#pragma once
#include "lib/@CLS@View_netgraph.hh"
#include "system/@NAME@/@NAME@.pb.h"

#include "View.h"

namespace system_@NAME@ {

struct @CLS@InView {
    using Ref = netgraph::@CLS@PluginRef;
    using State = system_@NAME@_@CLS@State;
    using Tell = std::function<void(const State&)>;

    static std::optional<State> read(Ref& plugin);
    static QVariantMap map(const State& s);
    static std::optional<QVariantMap> act(Ref& plugin, const ivx::ViewCall& call, const Tell& tell);
};

struct @CLS@ViewState {
    ivx::View<@CLS@InView> view;
};

}  // namespace system_@NAME@
