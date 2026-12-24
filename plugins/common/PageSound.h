// The turn of a plugin whose page plays (a film of YouTube's): asked of the audio service as the radio asks for its own
// (audiod/README.md, the part `page`). For the plugin's process; all of it on the node's thread.
//
//   the page says       playing()   its player plays or is about to; again at least every 20 s while it does
//                       paused()    the person paused it
//                       stopped()   the player is closed
//   the node hands on   decided()   each FocusDecision
//                       tick()      about once a second
//                       gone()      handle_info "down:...", the audio service has ended
//   say(word)           Play, Pause: what the page's player is to do now, for a call or another prompt
//                       Stop: the turn is lost (the radio plays, the service does not answer); it stays paused until a person
//                       plays it again
//
// The person's pause and the end give the turn back, and so does a page that says nothing for 30 s: it has gone. What the
// page says of a pause that we asked for is not the person's and changes nothing.
//
// In the plugin: `requires AudioFocus` and `AudioDecisions` in its model as web_radio has them, USES ivxaudio, and
//   PageSound<VideosPlugin, netgraph::AudioPortRef> sound{*this, start, say};
#pragma once

#include "GenServer.hh"
#include "NodeRef.hh"
#include "system/ivxaudio/ivxaudio.pb.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>

namespace ivx::plugin {

enum class PageWord { Play, Pause, Stop };

template <class Node, class Audio> class PageSound {
public:
    enum class Turn { None, Asked, Mine, Held };

    // `plugin`: the plugin's id, where it is not the node's own instance. `silent`: shorter in a test.
    PageSound(Node& node, std::string start, std::function<void(PageWord)> say, uint32_t plugin = Node::kTipcInstance,
              std::chrono::milliseconds silent = std::chrono::seconds(30))
        : node_(node), start_(std::move(start)), say_(std::move(say)), plugin_(plugin), silent_(silent) {}

    Turn turn() const { return turn_; }

    void playing() {
        heard_ = Clock::now();
        if (turn_ == Turn::Held) return say_(PageWord::Pause);  // not now; it goes on by itself
        if (turn_ != Turn::None) return;
        if (!audio_) {
            auto audio = std::make_unique<Audio>();
            if (!audio->connect(Reach)) return say_(PageWord::Stop);
            audio_ = std::move(audio);
            audio_->monitor(node_);
        }
        auto m = mine<system_ivxaudio_FocusRequest>();
        std::snprintf(m.service, sizeof m.service, "page");
        m.mode = system_ivxaudio_FocusMode_FocusMode_FOCUS_GAIN;
        const auto r = call(m);
        if (r.tag != ::theia::runtime::CallTag::Reply || r.reply.reason != system_ivxaudio_FocusReason_FocusReason_FOCUS_OK ||
            r.reply.state == system_ivxaudio_FocusState_FocusState_FOCUS_DENIED)
            return say_(PageWord::Stop);
        lease_ = r.reply.lease;
        revision_ = 0;
        turn_ = Turn::Asked;
        renewed_ = heard_;
        auto i = mine<system_ivxaudio_FocusIntent>();
        std::snprintf(i.service, sizeof i.service, "page");
        i.intent = system_ivxaudio_PlaybackIntent_PlaybackIntent_INTENT_PLAYING;
        call(i);
    }
    void paused() {
        heard_ = Clock::now();
        if (turn_ != Turn::Held) stopped();
    }
    void stopped() {
        if (turn_ == Turn::None) return;
        turn_ = Turn::None;
        if (!audio_) return;
        auto m = mine<system_ivxaudio_FocusRelease>();
        m.lease = lease_;
        call(m);
    }
    void decided(const system_ivxaudio_FocusDecision& d) {
        if (turn_ == Turn::None || d.lease != lease_ || d.revision < revision_) return;
        revision_ = d.revision;
        switch (d.state) {
        case system_ivxaudio_FocusState_FocusState_FOCUS_ACTIVE:
            if (turn_ == Turn::Held) {
                turn_ = Turn::Mine;
                heard_ = Clock::now();
                if (d.resume) say_(PageWord::Play);
            }
            turn_ = Turn::Mine;
            break;
        case system_ivxaudio_FocusState_FocusState_FOCUS_SUSPENDED:
            turn_ = Turn::Held;
            say_(PageWord::Pause);
            break;
        case system_ivxaudio_FocusState_FocusState_FOCUS_RELEASED:
        case system_ivxaudio_FocusState_FocusState_FOCUS_REVOKED:
        case system_ivxaudio_FocusState_FocusState_FOCUS_DENIED:
            turn_ = Turn::None;
            say_(PageWord::Stop);
            break;
        default: break;  // pending, delayed: it plays, and is heard when it is granted
        }
    }
    void tick() {
        if (turn_ == Turn::None || !audio_) return;
        const auto now = Clock::now();
        if (turn_ != Turn::Held && now - heard_ > silent_) return stopped();  // the page has gone
        if (now - renewed_ < Renew) return;
        renewed_ = now;
        auto m = mine<system_ivxaudio_FocusRenew>();
        m.lease = lease_;
        const auto r = call(m);  // a service that is busy has not said no
        if (r.tag != ::theia::runtime::CallTag::Reply || r.reply.reason != system_ivxaudio_FocusReason_FocusReason_FOCUS_UNKNOWN_LEASE) return;
        turn_ = Turn::None;
        say_(PageWord::Stop);
    }
    void gone() {
        audio_.reset();
        if (turn_ == Turn::None) return;
        turn_ = Turn::None;
        say_(PageWord::Stop);
    }

private:
    using Clock = std::chrono::steady_clock;
    static constexpr int Reach = 300, Answer = 500;  // ms the audio service has
    static constexpr std::chrono::seconds Renew{10};

    template <class M> M mine() const {
        M m{};
        m.plugin = plugin_;
        std::snprintf(m.start, sizeof m.start, "%s", start_.c_str());
        return m;
    }
    template <class M> auto call(const M& m) { return ::theia::runtime::call<system_ivxaudio_FocusAnswer>(*audio_, m, 0, Answer); }

    Node& node_;
    const std::string start_;
    const std::function<void(PageWord)> say_;
    const uint32_t plugin_;
    const std::chrono::milliseconds silent_;
    std::unique_ptr<Audio> audio_;
    Turn turn_ = Turn::None;
    uint64_t lease_ = 0, revision_ = 0;
    Clock::time_point heard_, renewed_;
};

}  // namespace ivx::plugin
