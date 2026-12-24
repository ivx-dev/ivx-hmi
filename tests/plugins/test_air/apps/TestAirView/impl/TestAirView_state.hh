#pragma once
#include "lib/TestAirView_netgraph.hh"
#include "system/test_air/test_air.pb.h"

#include "View.h"

namespace system_test_air {

struct TestAirInView {
    using Ref = netgraph::TestAirPluginRef;
    using State = system_test_air_AirState;
    using Tell = std::function<void(const State&)>;

    static std::optional<State> read(Ref& plugin);
    static QVariantMap map(const State& s);
    static std::optional<QVariantMap> act(Ref& plugin, const ivx::ViewCall& call, const Tell& tell);
};

struct TestAirViewState {
    ivx::View<TestAirInView> view;
};

}  // namespace system_test_air
