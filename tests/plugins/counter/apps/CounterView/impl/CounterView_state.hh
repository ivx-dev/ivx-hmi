#pragma once
#include "lib/CounterView_netgraph.hh"
#include "system/counter/counter.pb.h"

#include "View.h"

namespace system_counter {

struct CounterInView {
    using Ref = netgraph::CounterPluginRef;
    using State = system_counter_CounterState;
    using Tell = std::function<void(const State&)>;

    static std::optional<State> read(Ref& counter);
    static QVariantMap map(const State& s);
    static std::optional<QVariantMap> act(Ref& counter, const ivx::ViewCall& call, const Tell& tell);
};

struct CounterViewState {
    ivx::View<CounterInView> view;
};

}  // namespace system_counter
