#pragma once
#include "lib/NarrationView_netgraph.hh"
#include "system/nina_narration/nina_narration.pb.h"

#include "View.h"

namespace system_nina_narration {

struct NarrationInView {
    using Ref = netgraph::NarrationPluginRef;
    using State = system_nina_narration_NarrationState;
    using Tell = std::function<void(const State&)>;

    static std::optional<State> read(Ref& plugin);
    static QVariantMap map(const State& s);
    static std::optional<QVariantMap> act(Ref& plugin, const ivx::ViewCall& call, const Tell& tell);
};

struct NarrationViewState {
    ivx::View<NarrationInView> view;
};

}  // namespace system_nina_narration
