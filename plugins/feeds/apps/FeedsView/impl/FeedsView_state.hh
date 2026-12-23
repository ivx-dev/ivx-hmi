#pragma once
#include "lib/FeedsView_netgraph.hh"
#include "system/feeds/feeds.pb.h"

#include "View.h"

namespace system_feeds {

struct FeedsInView {
    using Ref = netgraph::FeedsPluginRef;
    using State = system_feeds_FeedsPage;
    using Tell = std::function<void(const State&)>;

    static std::optional<State> read(Ref& plugin);
    static QVariantMap map(const State& s);
    static std::optional<QVariantMap> act(Ref& plugin, const ivx::ViewCall& call, const Tell& tell);
};

struct FeedsViewState {
    ivx::View<FeedsInView> view;
};

}  // namespace system_feeds
