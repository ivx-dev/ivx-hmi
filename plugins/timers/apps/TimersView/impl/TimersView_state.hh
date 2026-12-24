#pragma once
#include "lib/TimersView_netgraph.hh"
#include "system/nina_timers/nina_timers.pb.h"

#include "View.h"

namespace system_nina_timers {

struct TimersInView {
    using Ref = netgraph::TimersPluginRef;
    using State = system_nina_timers_TimersState;
    using Tell = std::function<void(const State&)>;

    static std::optional<State> read(Ref& plugin);
    static QVariantMap map(const State& s);
    static std::optional<QVariantMap> act(Ref& plugin, const ivx::ViewCall& call, const Tell& tell);
};

struct TimersViewState {
    ivx::View<TimersInView> view;
};

}  // namespace system_nina_timers
