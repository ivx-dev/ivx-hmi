// What the radio's view node holds: the part common to all views, and how the radio fits it.
#pragma once
#include "lib/WebRadioView_netgraph.hh"
#include "system/web_radio/web_radio.pb.h"

#include "View.h"

namespace system_web_radio {

struct RadioInView {
    using Ref = netgraph::WebRadioPluginRef;
    using State = system_web_radio_RadioState;
    using Tell = std::function<void(const State&)>;

    static std::optional<State> read(Ref& radio);
    static QVariantMap map(const State& s);
    static std::optional<QVariantMap> act(Ref& radio, const ivx::ViewCall& call, const Tell& tell);
};

struct WebRadioViewState {
    ivx::View<RadioInView> view;
};

}  // namespace system_web_radio
