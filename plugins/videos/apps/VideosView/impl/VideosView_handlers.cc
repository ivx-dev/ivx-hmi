#include "lib/VideosView.hh"

#include "lib/ivx_plugin_codecs.hh"

namespace system_videos {

namespace rt = ::theia::runtime;

std::optional<VideosState> VideosInView::read(Ref& plugin) {
    const auto r = rt::call<VideosState>(plugin, VideosNow{}, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    return r.reply;
}

QVariantMap VideosInView::map(const State& s) {
    return {{"order", s.order == VIDEOS_PLAY ? "play" : s.order == VIDEOS_PAUSE ? "pause" : s.order == VIDEOS_STOP ? "stop" : ""}, {"number", s.number}};
}

// `playing`, `paused`, `closed`.
std::optional<QVariantMap> VideosInView::act(Ref& plugin, const ivx::ViewCall& call, const Tell& tell) {
    VideosSay m{};
    m.player = call.operation == QLatin1String("playing") ? VIDEOS_PLAYING : call.operation == QLatin1String("paused") ? VIDEOS_PAUSED
        : call.operation == QLatin1String("closed") ? VIDEOS_CLOSED : VIDEOS_PLAYER_UNKNOWN;
    const auto r = rt::call<VideosAnswer>(plugin, m, 0, 3000);  // it asks the audio service three times at most
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    tell(r.reply.state);
    return QVariantMap{{"done", r.reply.reason == system_ivx_plugin::PLUGIN_OK}};
}

void VideosView::init(VideosViewState& s) { s.view.init(*this); }
void VideosView::handle_cast(const VideosState& m, VideosViewState& s) { s.view.event(m); }
void VideosView::handle_info(const char* info, VideosViewState& s) { s.view.info(*this, info); }

}  // namespace system_videos
