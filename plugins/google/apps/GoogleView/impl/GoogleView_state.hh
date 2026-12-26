#pragma once
#include "lib/GoogleView_netgraph.hh"
#include "system/google/google.pb.h"

#include "View.h"

namespace system_google {

struct GoogleInView {
    using Ref = netgraph::GooglePluginRef;
    using State = system_google_GoogleState;
    using Tell = std::function<void(const State&)>;

    static std::optional<State> read(Ref& plugin);
    static QVariantMap map(const State& s);
    static std::optional<QVariantMap> act(Ref& plugin, const ivx::ViewCall& call, const Tell& tell);
};

struct GoogleViewState {
    ivx::View<GoogleInView> view;
};

}  // namespace system_google
