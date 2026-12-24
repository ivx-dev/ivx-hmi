#include "lib/VideosPlugin.hh"

#include "TimerService.hh"
#include "lib/ivx_plugin_codecs.hh"
#include "model.h"

#include <string_view>

namespace system_videos {
namespace {

namespace rt = ::theia::runtime;
using ivx::plugin::PageWord;

VideosState whole(const VideosPluginState& s) {
    VideosState m{};
    m.has_stamp = true;
    m.stamp.start[s.start.copy(m.stamp.start, sizeof m.stamp.start - 1)] = '\0';
    m.stamp.revision = s.revision;
    m.order = !s.number ? VIDEOS_ORDER_NONE : s.order == PageWord::Play ? VIDEOS_PLAY : s.order == PageWord::Pause ? VIDEOS_PAUSE : VIDEOS_STOP;
    m.number = s.number;
    return m;
}

}  // namespace

void VideosPlugin::init(VideosPluginState& s) {
    s.start = ivx::plugin::newStart();
    s.sound = std::make_unique<ivx::plugin::PageSound<VideosPlugin, netgraph::AudioPortRef>>(*this, s.start, [this, &s](PageWord word) {
        s.order = word;
        ++s.number;
        ++s.revision;
        broadcast_events_videos_state(whole(s));
    });
    pg_watch<VideosState>([this] { rt::post_info(*this, "listeners"); });
    s.attach = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Core,
                                                     ivx::plugin::Identity{tipc_instance(), "videos", s.start, "0.1.0", ivx::plugin::Model});
    rt::post_info(*this, "tick");
}

void VideosPlugin::handle_info(const char* info, VideosPluginState& s) {
    const std::string_view what = info;
    if (what == "tick") {
        s.sound->tick();
        rt::process_timers().send_after(1000, *this, "tick");
    } else if (what == "listeners") {
        broadcast_events_videos_state(whole(s));
    } else if (what.substr(0, 5) == "down:") {
        s.sound->gone();
    }
}

void VideosPlugin::handle_cast(const FocusDecision& m, VideosPluginState& s) { s.sound->decided(m); }

VideosState VideosPlugin::handle_call(const VideosNow&, VideosPluginState& s) { return whole(s); }

VideosAnswer VideosPlugin::handle_call(const VideosSay& m, VideosPluginState& s) {
    VideosAnswer out{};
    out.reason = system_ivx_plugin::PLUGIN_OK;
    if (m.player == VIDEOS_PLAYING) s.sound->playing();
    else if (m.player == VIDEOS_PAUSED) s.sound->paused();
    else if (m.player == VIDEOS_CLOSED) s.sound->stopped();
    else out.reason = system_ivx_plugin::PLUGIN_INVALID;
    out.has_state = true;
    out.state = whole(s);
    return out;
}

}  // namespace system_videos
