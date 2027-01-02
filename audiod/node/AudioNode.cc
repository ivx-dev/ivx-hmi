#include "AudioNode.h"

#include "lib/AudioPort.hh"
#include "lib/SeatPort.hh"

#include "TipcMux.hh"
#include "TipcTopology.hh"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <iterator>
#include <linux/tipc.h>
#include <map>
#include <mutex>
#include <sys/socket.h>
#include <sys/time.h>
#include <thread>
#include <unistd.h>

#ifndef THEIA_CODEC_system_ivxaudio_FocusDecision
#define THEIA_CODEC_system_ivxaudio_FocusDecision
THEIA_DECLARE_REMOTE_CODEC(system_ivxaudio_FocusDecision)
#endif

namespace system_ivxaudio {

using ivx::audio::Intent;
using ivx::audio::LeaseState;
using ivx::audio::Notice;
using ivx::audio::PluginAsk;
using ivx::audio::Reason;
using Mode = ivx::audio::FocusMode;

namespace {

#define STATE(name) system_ivxaudio_FocusState_FocusState_##name
#define NOTICE(name) system_ivxaudio_FocusNotice_FocusNotice_##name
#define REASON(name) system_ivxaudio_FocusReason_FocusReason_##name

system_ivxaudio_FocusState wire(LeaseState s) {
    switch (s) {
    case LeaseState::Requested: return STATE(FOCUS_STATE_UNKNOWN);
    case LeaseState::Delayed: return STATE(FOCUS_DELAYED);
    case LeaseState::Pending: return STATE(FOCUS_PENDING);
    case LeaseState::Active: return STATE(FOCUS_ACTIVE);
    case LeaseState::Suspended: return STATE(FOCUS_SUSPENDED);
    case LeaseState::Released: return STATE(FOCUS_RELEASED);
    case LeaseState::Revoked: return STATE(FOCUS_REVOKED);
    case LeaseState::Denied: return STATE(FOCUS_DENIED);
    }
    return STATE(FOCUS_STATE_UNKNOWN);
}

system_ivxaudio_FocusNotice wire(Notice n) {
    switch (n) {
    case Notice::None: return NOTICE(FOCUS_NOTICE_NONE);
    case Notice::Granted: return NOTICE(FOCUS_GRANTED);
    case Notice::Restored: return NOTICE(FOCUS_RESTORED);
    case Notice::Loss: return NOTICE(FOCUS_LOSS);
    case Notice::LossTransient: return NOTICE(FOCUS_LOSS_TRANSIENT);
    case Notice::LossTransientCanDuck: return NOTICE(FOCUS_LOSS_CAN_DUCK);
    }
    return NOTICE(FOCUS_NOTICE_NONE);
}

system_ivxaudio_FocusReason wire(Reason r) {
    switch (r) {
    case Reason::None: return REASON(FOCUS_OK);
    case Reason::UnknownApp: return REASON(FOCUS_UNKNOWN_PLUGIN);
    case Reason::UnknownStream: return REASON(FOCUS_UNKNOWN_SERVICE);
    case Reason::UnknownLease:
    case Reason::NotOwner:
    case Reason::StaleEpoch:
    case Reason::StaleToken: return REASON(FOCUS_UNKNOWN_LEASE);
    case Reason::QueueFull: return REASON(FOCUS_QUEUE_FULL);
    case Reason::Denied: return REASON(FOCUS_NOT_COMPATIBLE);
    case Reason::Expired: return REASON(FOCUS_EXPIRED);
    case Reason::BackendFailed:
    case Reason::BackendTimeout:
    case Reason::BackendRestarted:
    case Reason::BackendDegraded: return REASON(FOCUS_AUDIO_FAILED);
    case Reason::Preempted: return REASON(FOCUS_PREEMPTED);
    case Reason::UserIntent: return REASON(FOCUS_USER);
    case Reason::OwnerGone:
    case Reason::Released: return REASON(FOCUS_GIVEN_BACK);
    case Reason::Superseded: return REASON(FOCUS_SUPERSEDED);
    case Reason::StaleBinding:
    case Reason::InvalidValue: return REASON(FOCUS_INVALID);
    case Reason::InUse: return REASON(FOCUS_IN_USE);
    case Reason::NoDevice: return REASON(FOCUS_NO_CARD);
    }
    return REASON(FOCUS_INVALID);
}

FocusAnswer answer(AudioPortState& s, const PluginAsk& ask) {
    FocusAnswer out{};
    const auto a = s.host->asked(ask);
    out.reason = a ? wire(a->reason) : REASON(FOCUS_NO_ANSWER);
    if (!a) return out;
    out.lease = a->lease;
    out.state = wire(a->state);
    out.muted = a->muted;
    return out;
}

template <class M> PluginAsk from(PluginAsk::What what, const M& m) {
    PluginAsk ask;
    ask.what = what;
    ask.plugin = m.plugin;
    ask.start = m.start;
    return ask;
}

}  // namespace

void AudioPort::init(AudioPortState&) {}
void AudioPort::handle_info(const char*, AudioPortState&) {}

FocusAnswer AudioPort::handle_call(const FocusRequest& m, AudioPortState& s) {
    auto ask = from(PluginAsk::Request, m);
    ask.service = m.service;
    ask.role = m.role;
    ask.duration = m.duration_ms;
    switch (m.mode) {
    case system_ivxaudio_FocusMode_FocusMode_FOCUS_GAIN: ask.mode = Mode::Gain; break;
    case system_ivxaudio_FocusMode_FocusMode_FOCUS_GAIN_TRANSIENT: ask.mode = Mode::GainTransient; break;
    case system_ivxaudio_FocusMode_FocusMode_FOCUS_GAIN_MAY_DUCK: ask.mode = Mode::GainTransientMayDuck; break;
    default: break;
    }
    return answer(s, ask);
}

FocusAnswer AudioPort::handle_call(const FocusRenew& m, AudioPortState& s) {
    auto ask = from(PluginAsk::Renew, m);
    ask.lease = m.lease;
    return answer(s, ask);
}

FocusAnswer AudioPort::handle_call(const FocusRelease& m, AudioPortState& s) {
    auto ask = from(PluginAsk::Release, m);
    ask.lease = m.lease;
    return answer(s, ask);
}

FocusAnswer AudioPort::handle_call(const CallRouteAsk& m, AudioPortState& s) {
    auto ask = from(PluginAsk::Route, m);
    ask.service = m.service;
    ask.role = m.role;
    if (m.route == system_ivxaudio_CallRoute_CallRoute_ROUTE_CAR) ask.car = true;
    if (m.route == system_ivxaudio_CallRoute_CallRoute_ROUTE_HANDSET) ask.car = false;
    return answer(s, ask);
}

FocusAnswer AudioPort::handle_call(const CallMuteAsk& m, AudioPortState& s) {
    auto ask = from(PluginAsk::Mute, m);
    ask.service = m.service;
    ask.role = m.role;
    ask.on = m.on;
    return answer(s, ask);
}

FocusAnswer AudioPort::handle_call(const CallPhaseAsk& m, AudioPortState& s) {
    auto ask = from(PluginAsk::Phase, m);
    ask.service = m.service;
    ask.role = m.role;
    ask.link = m.link;
    ask.revision = m.revision;
    if (m.phase == system_ivxaudio_CallPhase_CallPhase_CALL_NONE) ask.phase = ivx::audio::CallPhase::None;
    if (m.phase == system_ivxaudio_CallPhase_CallPhase_CALL_RINGING) ask.phase = ivx::audio::CallPhase::Ringing;
    if (m.phase == system_ivxaudio_CallPhase_CallPhase_CALL_ACTIVE) ask.phase = ivx::audio::CallPhase::Active;
    return answer(s, ask);
}

FocusAnswer AudioPort::handle_call(const FocusIntent& m, AudioPortState& s) {
    auto ask = from(PluginAsk::Report, m);
    ask.service = m.service;
    ask.role = m.role;
    switch (m.intent) {
    case system_ivxaudio_PlaybackIntent_PlaybackIntent_INTENT_PLAYING: ask.intent = Intent::Playing; break;
    case system_ivxaudio_PlaybackIntent_PlaybackIntent_INTENT_PAUSED: ask.intent = Intent::Paused; break;
    case system_ivxaudio_PlaybackIntent_PlaybackIntent_INTENT_STOPPED: ask.intent = Intent::Stopped; break;
    case system_ivxaudio_PlaybackIntent_PlaybackIntent_INTENT_SOURCE_CHANGED: ask.intent = Intent::SourceChanged; break;
    default: break;
    }
    return answer(s, ask);
}

}  // namespace system_ivxaudio

namespace system_heard_from {

void SeatPort::init(SeatPortState&) {}
void SeatPort::handle_info(const char*, SeatPortState&) {}

HeardAnswer SeatPort::handle_call(const HeardFrom& m, SeatPortState& s) {
    const auto heard = s.host->heard(m.begins, m.ends);
    HeardAnswer out{};
    out.stand_in = heard.standIn;
    switch (heard.seat) {
    case ivx::audio::Heard::Driver: out.seat = system_heard_from_HeardSeat_HeardSeat_HEARD_DRIVER; break;
    case ivx::audio::Heard::FrontPassenger: out.seat = system_heard_from_HeardSeat_HeardSeat_HEARD_FRONT_PASSENGER; break;
    case ivx::audio::Heard::Rear: out.seat = system_heard_from_HeardSeat_HeardSeat_HEARD_REAR; break;
    case ivx::audio::Heard::NotDetermined: break;
    }
    for (const auto& r : heard.readings) {
        if (out.readings_count == std::size(out.readings)) break;
        auto& to = out.readings[out.readings_count++];
        to.before_ms = r.beforeMs;
        to.degrees = r.degrees;
    }
    return out;
}

}  // namespace system_heard_from

namespace ivx::audio {
namespace {

using namespace system_ivxaudio;
using system_heard_from::HeardAnswer;
using system_heard_from::HeardFrom;
using system_heard_from::SeatPort;

// The lower nodes of all plugins: one type, the instance is the plugin's id
// (ivx manifests/addresses.yaml, role `plugin`).
constexpr uint32_t PluginType = 0xd0495301;
struct AnyPlugin {
    static constexpr const char* kNodeName = "plugin";
};

constexpr int Reach = 1000;      // ms a plugin has to take the connection, and each message

// A thread for each plugin: one that is stuck holds up neither the sound nor the
// other plugins.
class PluginTeller : public Teller {
public:
    PluginTeller(uint32_t plugin, std::function<void()> lost) : plugin_(plugin), lost_(std::move(lost)) {
        thread_ = std::thread([this] {
            if (!run()) lost_();
            done_ = true;
        });
    }
    ~PluginTeller() override {
        close();
        thread_.join();
    }
    void tell(const FocusEvent& e) override {
        FocusDecision m{};
        m.revision = e.revision;
        m.lease = e.lease;
        m.state = wire(e.state);
        m.notice = wire(e.notice);
        m.reason = wire(e.reason);
        m.resume = e.resume;
        {
            const std::lock_guard lock(mutex_);
            waiting_.push_back(m);
        }
        changed_.notify_one();
    }
    void close() override {
        {
            const std::lock_guard lock(mutex_);
            closing_ = true;
        }
        changed_.notify_one();
    }
    bool closed() const override { return done_; }

private:
    bool run() {  // false: it cannot be told
        ::theia::runtime::RemoteRef<AnyPlugin, PluginType, 0> ref;
        if (!ref.connect_instance(plugin_, Reach)) return stopped();
        const timeval limit{Reach / 1000, 0};
        ::setsockopt(ref.client().fd(), SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof limit);
        for (;;) {
            FocusDecision next;
            {
                std::unique_lock lock(mutex_);
                changed_.wait(lock, [this] { return closing_ || !waiting_.empty(); });
                if (closing_) return true;
                next = waiting_.front();
                waiting_.pop_front();
            }
            if (!ref.cast_(next)) return stopped();
        }
    }
    bool stopped() {
        const std::lock_guard lock(mutex_);
        return closing_;
    }

    const uint32_t plugin_;
    const std::function<void()> lost_;
    std::mutex mutex_;
    std::condition_variable changed_;
    std::deque<FocusDecision> waiting_;
    bool closing_ = false;
    std::atomic<bool> done_ = false;
    std::thread thread_;
};

class TheiaNode : public AudioNode {
public:
    explicit TheiaNode(Host& host) { node_.state().host = seat_.state().host = &host; }
    ~TheiaNode() override {
        plugins_.stop();
        mux_.stop();
        seat_.stop();
        node_.stop();
    }
    bool open(std::string* error) {
        // A second program can bind the same address, and TIPC would share the calls
        // out between the two: so whoever is there already is asked for first.
        if (::theia::runtime::TipcClient other; other.connect(AudioPort::kTipcType, AudioPort::kTipcInstance, 100, 50)) {
            *error = "another audio service has the plugins' address";
            return false;
        }
        ::theia::runtime::set_process_mux(&mux_);
        auto* bound = mux_.bind_node(node_, AudioPort::kTipcType, AudioPort::kTipcInstance);
        auto* heard = mux_.bind_node(seat_, SeatPort::kTipcType, SeatPort::kTipcInstance);
        if (!bound || !heard) {
            *error = "TIPC gives no address here (is the kernel's module loaded?)";
            return false;
        }
        mux_.register_call<FocusRequest, FocusAnswer>(bound, node_);
        mux_.register_call<FocusRenew, FocusAnswer>(bound, node_);
        mux_.register_call<FocusRelease, FocusAnswer>(bound, node_);
        mux_.register_call<FocusIntent, FocusAnswer>(bound, node_);
        mux_.register_call<CallRouteAsk, FocusAnswer>(bound, node_);
        mux_.register_call<CallMuteAsk, FocusAnswer>(bound, node_);
        mux_.register_call<CallPhaseAsk, FocusAnswer>(bound, node_);
        mux_.register_call<HeardFrom, HeardAnswer>(heard, seat_);
        plugins_.subscribe(PluginType, 1, ~0u);
        // One that leaves, also while another process has the same address.
        if (!plugins_.start([host = node_.state().host, there = std::map<uint32_t, uint32_t>()](const auto& e) mutable {
                if (e.publications < std::exchange(there[e.instance], e.publications)) host->gone(e.instance);
            })) {
            *error = "TIPC's name table cannot be watched";
            return false;
        }
        mux_.start();
        node_.start();
        seat_.start();
        return true;
    }
    std::unique_ptr<Teller> teller(uint32_t plugin, std::function<void()> lost) override {
        return std::make_unique<PluginTeller>(plugin, std::move(lost));
    }

private:
    ::theia::runtime::TipcMux mux_;
    AudioPort node_;
    SeatPort seat_;
    ::theia::runtime::TipcTopology plugins_;
};

}  // namespace

std::unique_ptr<AudioNode> AudioNode::start(Host& host, std::string* error) {
    auto node = std::make_unique<TheiaNode>(host);
    if (!node->open(error)) return nullptr;
    return node;
}

}  // namespace ivx::audio
