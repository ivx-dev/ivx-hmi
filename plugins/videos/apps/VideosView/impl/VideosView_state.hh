#pragma once
#include "lib/VideosView_netgraph.hh"
#include "system/videos/videos.pb.h"

#include "View.h"

namespace system_videos {

struct VideosInView {
    using Ref = netgraph::VideosPluginRef;
    using State = system_videos_VideosState;
    using Tell = std::function<void(const State&)>;

    static std::optional<State> read(Ref& plugin);
    static QVariantMap map(const State& s);
    static std::optional<QVariantMap> act(Ref& plugin, const ivx::ViewCall& call, const Tell& tell);
};

struct VideosViewState {
    ivx::View<VideosInView> view;
};

}  // namespace system_videos
