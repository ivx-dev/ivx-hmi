// The FM radio's process: messages in, messages out. What the radio does is //fm (IVX-INF 4.2). Its tuner is the
// stand-in unless IVX_FM_TUNER names another; the receiver's port is open (RtlSdr.h). Nothing here is Nina's: it works
// with her core not running, and it opens no network.
#include "lib/FmRadioPlugin.hh"

#include "RtlSdr.h"
#include "TimerService.hh"
#include "lib/ivx_plugin_codecs.hh"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <string_view>

// The audio service's words, without their package.
#define FOCUS(kind, word) system_ivxaudio_Focus##kind##_Focus##kind##_FOCUS_##word
#define INTENT(word) system_ivxaudio_PlaybackIntent_PlaybackIntent_INTENT_##word

namespace system_fm_radio {
namespace {

namespace rt = ::theia::runtime;
using namespace ivx::fm;

constexpr const char* Name = "fm-radio";  // as in plugin.yaml
constexpr const char* Service = "fm-tuner";  // the system part that makes its sound (plugin.yaml)
constexpr int Reach = 300, Answer_ = 500;     // ms the audio service has
constexpr int Every = 50;                     // ms between looks at the tuner and the time

Millis now() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

template <size_t N> void put(char (&to)[N], std::string_view from) { to[from.copy(to, N - 1)] = '\0'; }
template <size_t N> std::string text(const char (&from)[N]) { return std::string(from, strnlen(from, N)); }

FmPhase wire(Phase p) {
    switch (p) {
    case Phase::Starting: return FM_PHASE_STARTING;
    case Phase::Tuning: return FM_PHASE_TUNING;
    case Phase::Seeking: return FM_PHASE_SEEKING;
    case Phase::Tuned: return FM_PHASE_TUNED;
    case Phase::NoStation: return FM_PHASE_NO_STATION;
    case Phase::Unavailable: return FM_PHASE_UNAVAILABLE;
    }
    return FM_PHASE_UNKNOWN;
}

FmProblem wire(Problem p) {
    switch (p) {
    case Problem::None: return FM_PROBLEM_NONE;
    case Problem::NoStation: return FM_PROBLEM_NO_STATION;
    case Problem::NothingFound: return FM_PROBLEM_NOTHING_FOUND;
    case Problem::TunerGone: return FM_PROBLEM_TUNER_GONE;
    case Problem::TunerUnavailable: return FM_PROBLEM_TUNER_UNAVAILABLE;
    case Problem::OtherSource: return FM_PROBLEM_OTHER_SOURCE;
    case Problem::AudioNoAnswer: return FM_PROBLEM_AUDIO_NO_ANSWER;
    case Problem::AudioGone: return FM_PROBLEM_AUDIO_GONE;
    case Problem::TurnRanOut: return FM_PROBLEM_TURN_RAN_OUT;
    }
    return FM_PROBLEM_NONE;
}

FmReason wire(Reason r) {
    switch (r) {
    case Reason::Pending: return FM_REASON_PENDING;
    case Reason::Done: return FM_REASON_DONE;
    case Reason::Invalid: return FM_REASON_INVALID;
    case Reason::Stale: return FM_REASON_STALE;
    case Reason::Conflict: return FM_REASON_CONFLICT;
    case Reason::Refused: return FM_REASON_REFUSED;
    case Reason::Busy: return FM_REASON_BUSY;
    case Reason::Unavailable: return FM_REASON_UNAVAILABLE;
    case Reason::NotKept: return FM_REASON_NOT_KEPT;
    }
    return FM_REASON_UNKNOWN;
}

FmState whole(const FmRadioPluginState& s) {
    const State& r = s.fm->state();
    FmState m{};
    m.has_stamp = true;
    put(m.stamp.start, s.start);
    m.stamp.revision = r.revision;
    m.stamp.active = r.wanted;
    m.tuning = r.tuning;
    m.phase = wire(r.phase);
    m.confirmed_hz = r.confirmed;
    m.pending_hz = r.pending;
    m.level_known = r.level.valid;
    m.level = r.level.valid ? r.level.value : 0;
    m.stereo_known = r.stereo.valid;
    m.stereo = r.stereo.valid && r.stereo.value;
    m.name_known = r.rds.valid;
    if (r.rds.valid) put(m.name, r.rds.value);
    m.wanted = r.wanted;
    m.audible = r.audible;
    m.problem = wire(r.problem);
    put(m.profile, r.profile);
    m.presets_hz_count = Presets;
    for (int i = 0; i < Presets; ++i) m.presets_hz[i] = r.presets[i];
    put(m.tuner, s.tuner);
    return m;
}

FmAnswer answer(const Answer& a, const FmRadioPluginState& s) {
    FmAnswer m{};
    m.reason = wire(a.reason);
    m.has_state = true;
    m.state = whole(s);
    return m;
}

Stored stored(const FmKept& k) {
    Stored s;
    s.plan = text(k.plan);
    for (int i = 0; i < Presets; ++i) s.hz[i] = k.slot[i] * 1000;
    return s;
}

// The active profile (plugins/profile, IVX-INF 4.6): whose presets these are. Followed only to a newer epoch: an older
// or the same one changes nothing. Its switch makes every request made before it stale (the tuning revision moves).
void follow(FmRadioPluginState& s, const std::string& name, uint64_t epoch) {
    if (epoch <= s.epoch) return;
    if (!s.kept->choose(name)) {
        rt::process_logger().warn("the active profile is no folder's name, so its presets are not opened: " + name);
        return;
    }
    s.epoch = epoch;
    s.fm->profile(name, stored(s.kept->now()));
}

// Read before each request that touches the presets: what a broadcast told may not have come (no supervisor), and a
// request after a switch must not be judged by the profile before it. No node (IVX_PROFILES off): the account's,
// "default", as before; looked for again after a while, not at every request.
void readProfile(FmRadioPluginState& s) {
    using Clock = std::chrono::steady_clock;
    if (!s.profileNode) {
        if (s.profileTried != Clock::time_point{} && Clock::now() - s.profileTried < std::chrono::seconds(10)) return;
        auto node = std::make_unique<netgraph::ProfilePluginRef>();
        if (!node->connect(Reach)) {
            s.profileTried = Clock::now();
            return;
        }
        s.profileNode = std::move(node);
    }
    const auto r = rt::call<ActiveProfile>(*s.profileNode, ProfileNow{}, 0, Answer_);
    if (r.tag != rt::CallTag::Reply) {
        s.profileNode.reset();
        s.profileTried = Clock::now();
        return;
    }
    follow(s, std::string(r.reply.profile, ::strnlen(r.reply.profile, sizeof r.reply.profile)), r.reply.epoch);
}

Lease lease(system_ivxaudio_FocusState s) {
    switch (s) {
    case FOCUS(State, DELAYED): return Lease::Delayed;
    case FOCUS(State, ACTIVE): return Lease::Active;
    case FOCUS(State, SUSPENDED): return Lease::Suspended;
    case FOCUS(State, RELEASED):
    case FOCUS(State, REVOKED): return Lease::Revoked;
    case FOCUS(State, DENIED): return Lease::Denied;
    default: return Lease::Pending;
    }
}

Notice notice(system_ivxaudio_FocusNotice n) {
    switch (n) {
    case FOCUS(Notice, GRANTED): return Notice::Granted;
    case FOCUS(Notice, RESTORED): return Notice::Restored;
    case FOCUS(Notice, LOSS): return Notice::Loss;
    case FOCUS(Notice, LOSS_TRANSIENT): return Notice::LossTransient;
    case FOCUS(Notice, LOSS_CAN_DUCK): return Notice::LossCanDuck;
    default: return Notice::None;
    }
}

}  // namespace

// ---- The audio service. Each call is bounded: 300 + 3 x 500 ms at most in a handler, under handler_limit_ms.

template <class M> M Turn::mine() const {
    M m{};
    m.plugin = FmRadioPlugin::kTipcInstance;
    put(m.start, start_);
    return m;
}

Asked Turn::request() {
    if (!audio_) {
        auto audio = std::make_unique<netgraph::AudioPortRef>();
        if (!audio->connect(Reach)) return {};
        audio_ = std::move(audio);
        audio_->monitor(node_);
    }
    auto m = mine<FocusRequest>();
    put(m.service, Service);
    m.mode = FOCUS(Mode, GAIN);
    const auto r = rt::call<FocusAnswer>(*audio_, m, 0, Answer_);
    if (r.tag != rt::CallTag::Reply || r.reply.reason == FOCUS(Reason, NO_ANSWER)) return {};
    if (r.reply.reason != FOCUS(Reason, OK)) return {true, 0, Lease::Denied};
    return {true, r.reply.lease, lease(r.reply.state)};
}

bool Turn::renew(uint64_t lease) {
    if (!audio_) return true;  // "down" says the rest
    auto m = mine<FocusRenew>();
    m.lease = lease;
    const auto r = rt::call<FocusAnswer>(*audio_, m, 0, Answer_);
    return r.tag != rt::CallTag::Reply || r.reply.reason != FOCUS(Reason, UNKNOWN_LEASE);
}

void Turn::release(uint64_t lease) {
    if (!audio_) return;
    auto m = mine<FocusRelease>();
    m.lease = lease;
    rt::call<FocusAnswer>(*audio_, m, 0, Answer_);
}

void Turn::intent(Intent intent) {
    if (!audio_) return;
    auto m = mine<FocusIntent>();
    put(m.service, Service);
    m.intent = intent == Intent::Playing ? INTENT(PLAYING) : intent == Intent::Stopped ? INTENT(STOPPED) : INTENT(SOURCE_CHANGED);
    rt::call<FocusAnswer>(*audio_, m, 0, Answer_);
}

// ---- The node.

void FmRadioPlugin::init(FmRadioPluginState& s) {
    s.start = ivx::plugin::newStart();
    Band band = europe();
    const char* which = std::getenv("IVX_FM_TUNER");
    if (which && std::string_view(which) == "rtl-sdr") {  // its port is open: BLOCKED, there is no receiver
        s.tuner = "rtl-sdr";
        s.device = std::make_unique<RtlSdr>();
        rt::process_logger().warn("the RTL-SDR receiver is not written yet: no tuner");
    } else {
        s.tuner = "stand-in";
        band.stereo = band.rds = true;  // its stations say both
        auto standIn = std::make_unique<StandIn>(band, now, [&s](const Reading& r) { s.fm->heard(r); });
        s.standIn = standIn.get();
        s.device = std::move(standIn);
        rt::process_logger().warn("STAND-IN: the FM tuner is invented stations, no receiver");
    }
    s.kept = std::make_unique<ivx::plugin::ProfileSettings<FmKept>>(Name, "default");
    s.turn = std::make_unique<Turn>(*this, s.start);
    s.fm = std::make_unique<Fm>(
        band, *s.device, *s.turn, now,
        [&s](const Stored& next) {
            FmKept k{};
            put(k.plan, next.plan);
            for (int i = 0; i < Presets; ++i) k.slot[i] = next.hz[i] / 1000;
            const bool kept = s.kept->set(k, s.kept->revision()) == ivx::plugin::ProfileSettings<FmKept>::Set::Done;
            if (!kept) rt::process_logger().warn("the presets were not kept: " + s.kept->wrong());
            return kept;
        },
        [this, &s](const ivx::fm::State&) { broadcast_events_fm_state(whole(s)); });
    pg_watch<FmState>([this] { rt::post_info(*this, "listeners"); });
    s.fm->profile(s.kept->profile(), stored(s.kept->now()));
    readProfile(s);
    s.attach = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Core, ivx::plugin::Identity{tipc_instance(), Name, s.start, "0.1.0", ""});
    rt::post_info(*this, "tick");
}

void FmRadioPlugin::handle_info(const char* info, FmRadioPluginState& s) {
    const std::string_view what = info;
    if (what == "tick") {
        if (s.standIn) s.standIn->step();
        s.fm->tick();
        rt::process_timers().send_after(Every, *this, "tick");
    } else if (what == "listeners") {
        broadcast_events_fm_state(whole(s));
    } else if (what.substr(0, 5) == "down:") {  // the audio service: whoever comes next knows no lease of ours
        s.turn->gone();
        s.fm->audioGone();
    }
}

void FmRadioPlugin::handle_cast(const FocusDecision& m, FmRadioPluginState& s) {
    s.fm->decided({m.revision, m.lease, lease(m.state), notice(m.notice), m.reason == FOCUS(Reason, EXPIRED), m.resume,
                   m.reason == FOCUS(Reason, AUDIO_FAILED), m.reason == FOCUS(Reason, USER)});
}

FmState FmRadioPlugin::handle_call(const FmNow&, FmRadioPluginState& s) {
    readProfile(s);
    return whole(s);
}

// A switch told (the active profile's broadcast): followed at once, so the state shows that profile's presets.
void FmRadioPlugin::handle_cast(const ActiveProfile& m, FmRadioPluginState& s) {
    follow(s, std::string(m.profile, ::strnlen(m.profile, sizeof m.profile)), m.epoch);
}

FmBand FmRadioPlugin::handle_call(const FmBandGet&, FmRadioPluginState& s) {
    const Band& b = s.fm->band();
    FmBand m{};
    put(m.plan, b.plan);
    m.least_hz = b.least;
    m.most_hz = b.most;
    m.step_hz = b.step;
    m.deemphasis_us = b.deemphasis_us;
    m.stereo = b.stereo;
    m.rds = b.rds;
    return m;
}

FmAnswer FmRadioPlugin::handle_call(const FmTune& m, FmRadioPluginState& s) {
    return answer(s.fm->tune(m.frequency_hz, text(m.id), m.expected), s);
}

FmAnswer FmRadioPlugin::handle_call(const FmSeek& m, FmRadioPluginState& s) {
    return answer(s.fm->seek(m.direction, text(m.id), m.expected), s);
}

FmAnswer FmRadioPlugin::handle_call(const FmCancelSeek&, FmRadioPluginState& s) { return answer(s.fm->cancelSeek(), s); }

FmAnswer FmRadioPlugin::handle_call(const FmSave& m, FmRadioPluginState& s) {
    readProfile(s);
    return answer(s.fm->savePreset(int(m.slot), text(m.id), m.expected), s);
}

FmAnswer FmRadioPlugin::handle_call(const FmRecall& m, FmRadioPluginState& s) {
    readProfile(s);
    return answer(s.fm->recallPreset(int(m.slot), text(m.id), m.expected), s);
}

FmAnswer FmRadioPlugin::handle_call(const FmPlay&, FmRadioPluginState& s) { return answer(s.fm->play(), s); }

FmAnswer FmRadioPlugin::handle_call(const FmStop&, FmRadioPluginState& s) { return answer(s.fm->stop(), s); }

// SEC-T02: "profile strings are not credentials" (IVX-SEC :81). A request that names a profile is refused, and nothing
// changes: whose presets these are is the active profile's (plugins/profile), as it tells it.
FmAnswer FmRadioPlugin::handle_call(const FmProfile&, FmRadioPluginState& s) {
    return answer({Reason::Refused, s.fm->state().tuning}, s);
}

}  // namespace system_fm_radio
