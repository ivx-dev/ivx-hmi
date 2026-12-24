#pragma once
#include "lib/AgendaView_netgraph.hh"
#include "system/nina_agenda/nina_agenda.pb.h"

#include "PageView.h"

namespace system_nina_agenda {

struct AgendaInView {
    using Ref = netgraph::AgendaPluginRef;
    using State = system_nina_agenda_AgendaState;
    using Tell = std::function<void(const State&)>;

    static std::optional<State> read(Ref& plugin);
    static QVariantMap map(const State& s);
    static std::optional<QVariantMap> act(Ref& plugin, const ivx::ViewCall& call, const Tell& tell);
};

struct AgendaViewState {
    ivx::PageView<netgraph::AgendaPluginRef, AgendaInView> view;
};

}  // namespace system_nina_agenda
