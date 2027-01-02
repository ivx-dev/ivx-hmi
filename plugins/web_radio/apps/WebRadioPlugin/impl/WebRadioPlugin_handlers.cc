// The radio's process: messages in, messages out. What the radio does is //radio.
#include "lib/WebRadioPlugin.hh"

#include "TimerService.hh"
#include "lib/ivx_plugin_codecs.hh"
#include "Settings.h"
#include "model.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iterator>
#include <sstream>
#include <string_view>

// The audio service's words, without their package.
#define FOCUS(kind, word) system_ivxaudio_Focus##kind##_Focus##kind##_FOCUS_##word
#define INTENT(word) system_ivxaudio_PlaybackIntent_PlaybackIntent_INTENT_##word

namespace system_web_radio {
namespace {

namespace rt = ::theia::runtime;
using namespace ivx::radio;
using namespace system_ivx_plugin;

constexpr const char* Name = "web-radio";  // as in plugin.yaml
constexpr const char* Player = "mpd";      // the system part that makes the sound
constexpr const char* Agent = "ivx-radio/0.1";  // what the directory is told of who asks
constexpr int Reach = 300, Answer_ = 500;  // ms the audio service has

Millis now() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

template <size_t N> void put(char (&to)[N], const std::string& from) {
    size_t n = std::min(from.size(), N - 1);
    while (n && n < from.size() && (from[n] & 0xC0) == 0x80) --n;  // never half a character
    to[from.copy(to, n)] = '\0';
}

RadioPhase wire(Phase p) {
    switch (p) {
    case Phase::Stopped: return RADIO_STOPPED;
    case Phase::Waiting: return RADIO_WAITING;
    case Phase::Starting: return RADIO_STARTING;
    case Phase::Playing: return RADIO_PLAYING;
    case Phase::Paused: return RADIO_PAUSED;
    }
    return RADIO_PHASE_UNKNOWN;
}

RadioWaits wire(Waits w) {
    switch (w) {
    case Waits::Nothing: return RADIO_WAITS_FOR_NOTHING;
    case Waits::Turn: return RADIO_WAITS_FOR_ITS_TURN;
    case Waits::OtherSound: return RADIO_WAITS_FOR_ANOTHER_SOUND;
    case Waits::CarsSound: return RADIO_WAITS_FOR_THE_CARS_SOUND;
    }
    return RADIO_WAITS_FOR_NOTHING;
}

RadioProblem wire(Problem p) {
    switch (p) {
    case Problem::None: return RADIO_PROBLEM_NONE;
    case Problem::DidNotPlay: return RADIO_STATION_DID_NOT_PLAY;
    case Problem::StoppedAtOnce: return RADIO_STATION_STOPPED_AT_ONCE;
    case Problem::NoSound: return RADIO_STATION_NO_SOUND;
    case Problem::StoppedPlaying: return RADIO_STATION_STOPPED;
    case Problem::WentQuiet: return RADIO_STATION_WENT_QUIET;
    case Problem::NoOtherStation: return RADIO_NO_OTHER_STATION;
    case Problem::PlayerNotReachable: return RADIO_PLAYER_NOT_REACHABLE;
    case Problem::PlayerNoAnswer: return RADIO_PLAYER_NO_ANSWER;
    case Problem::PlayerRefused: return RADIO_PLAYER_REFUSED;
    case Problem::OtherSource: return RADIO_OTHER_SOURCE;
    case Problem::AudioNoAnswer: return RADIO_AUDIO_NO_ANSWER;
    case Problem::AudioGone: return RADIO_AUDIO_GONE;
    case Problem::TurnRanOut: return RADIO_TURN_RAN_OUT;
    case Problem::NoSuchStation: return RADIO_NO_SUCH_STATION;
    case Problem::NothingPlays: return RADIO_NOTHING_PLAYS;
    case Problem::NotKept: return RADIO_NOT_KEPT;
    case Problem::NoInternet: return RADIO_NO_INTERNET;
    }
    return RADIO_PROBLEM_NONE;
}

RadioSearch wire(Search s) {
    switch (s) {
    case Search::None: return RADIO_SEARCH_NONE;
    case Search::Searching: return RADIO_SEARCHING;
    case Search::Done: return RADIO_SEARCH_DONE;
    case Search::Offline: return RADIO_SEARCH_OFFLINE;
    }
    return RADIO_SEARCH_NONE;
}

PluginReason wire(Reason r) {
    switch (r) {
    case Reason::Ok: return PLUGIN_OK;
    case Reason::Refused: return PLUGIN_REFUSED;
    case Reason::Invalid: return PLUGIN_INVALID;
    case Reason::NoSuch: return PLUGIN_NO_SUCH;
    }
    return PLUGIN_REASON_UNKNOWN;
}

template <class M> void stamp(M& m, const WebRadioPluginState& s) {
    m.has_stamp = true;
    put(m.stamp.start, s.start);
    m.stamp.revision = s.radio->state().revision;
    // Paused by the car, too: it goes on by itself. No `link`: a station that is silent is not the radio's service.
    m.stamp.active = s.radio->state().phase != Phase::Stopped;
}

template <size_t N, size_t M> void ids(char (&to)[N][M], pb_size_t& count, const std::vector<std::string>& from) {
    for (const auto& id : from)
        if (count < N) put(to[count++], id);
}

// What was liked and heard, in the file of the plugin's settings (plugins/common): the ids with a space between.
std::vector<std::string> words(const std::string& line) {
    std::istringstream in(line);
    return {std::istream_iterator<std::string>(in), {}};
}
std::string line(const std::vector<std::string>& ids) {
    std::string out;
    for (const auto& id : ids) out += (out.empty() ? "" : " ") + id;
    return out;
}

RadioState whole(const WebRadioPluginState& s) {
    const auto& r = s.radio->state();
    RadioState m{};
    stamp(m, s);
    m.phase = wire(r.phase);
    put(m.station, r.station);
    put(m.name, r.name);
    m.wanted = r.wanted;
    m.problem = wire(r.problem);
    put(m.problem_station, r.about);
    put(m.before, r.before);
    ids(m.liked, m.liked_count, r.liked);
    ids(m.lately, m.lately_count, r.lately);
    put(m.query, r.query);
    m.search = wire(r.search);
    m.waits_for = wire(r.waits);
    return m;
}

template <class M> void list(M& m, const Radio& radio, const std::vector<Station>& stations) {
    for (const auto& station : stations) {
        if (m.stations_count == std::size(m.stations)) break;
        auto& to = m.stations[m.stations_count++];
        put(to.station, station.id);
        put(to.name, station.name);
        put(to.genre, station.genre);
        to.aside = radio.aside(station);
    }
}

RadioAnswer answer(const Answer& a, const WebRadioPluginState& s) {
    RadioAnswer m{};
    m.reason = wire(a.reason);
    m.problem = wire(a.problem);
    m.has_state = true;
    m.state = whole(s);
    if (a.problem == Problem::NoSuchStation) list(m, *s.radio, s.radio->list());  // so that who asked can correct itself
    return m;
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

// The directory's answer, on the thread of `get`.
void askDirectory(WebRadioPluginState& s, const std::string& name, ivx::net::Get::Done done) {
    if (!s.get) {
        const auto host = s.directory.substr(s.directory.find("://") + 3);
        s.get = std::make_unique<ivx::net::Get>(Agent, std::vector{host}, s.directory.substr(0, s.directory.find(':')));
    }
    s.get->ask(s.directory + searchPath(name), {}, std::move(done));
}

std::optional<std::vector<Station>> found(const ivx::net::Answer& a, const std::string& name, const WebRadioPluginState& s) {
    auto stations = a.what == ivx::net::Answer::Answered && a.status == 200 ? readFound(a.body, name, s.mpd->plays()) : std::nullopt;
    if (!stations) rt::process_logger().warn("the directory of stations did not answer: " + (a.problem.empty() ? std::to_string(a.status) : a.problem));
    return stations;
}

}  // namespace

// ---- The audio service. Each call is bounded, and a handler makes three at most:
// 300 + 3 x 500 ms, well under this node's handler_limit_ms.

template <class M> M Turn::mine() const {
    M m{};
    m.plugin = WebRadioPlugin::kTipcInstance;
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
    put(m.service, Player);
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
    // A service that is busy has not said no. It ends the lease itself if it must.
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
    put(m.service, Player);
    m.intent = intent == Intent::Playing ? INTENT(PLAYING) : intent == Intent::Stopped ? INTENT(STOPPED) : INTENT(SOURCE_CHANGED);
    rt::call<FocusAnswer>(*audio_, m, 0, Answer_);
}

// ---- The node.

void WebRadioPlugin::init(WebRadioPluginState& s) {
    s.start = ivx::plugin::newStart();
    const char* socket = std::getenv("IVX_MPD_SOCKET");
    s.mpd = std::make_unique<Mpd>(socket ? socket : "/run/mpd/socket", [this, &s](const Reading& r) {
        {
            const std::lock_guard lock(s.mutex);
            s.heard.push_back(r);
        }
        rt::post_info(*this, "heard");
    });
    s.kept = std::make_unique<ivx::plugin::Kept>(Name);
    s.turn = std::make_unique<Turn>(*this, s.start);
    s.radio = std::make_unique<Radio>(*s.mpd, *s.turn, now, [this, &s](const ivx::radio::State& now) {
        bool kept = s.kept->keep(now.wanted ? now.station : std::string());
        if (now.phase == Phase::Playing) kept = s.kept->held();
        if (!kept)
            rt::process_logger().warn("cannot write what plays: after a crash the radio would be quiet");
        broadcast_events_radio_state(whole(s));
        if (s.nina) s.nina->changed(now.revision);
    });
    if (const char* other = std::getenv("IVX_RADIO_DIRECTORY")) {  // for tests: a server of their own, "http://127.0.0.1:PORT"
        s.directory = other;
        rt::process_logger().warn("STAND-IN: stations are looked for at " + s.directory);
    }
    // A station asked for by a name that is none of the radio's.
    s.radio->asksDirectory([this, &s](uint64_t number, const std::string& words) {
        askDirectory(s, words, [this, &s, number, words](ivx::net::Answer a) {
            {
                const std::lock_guard lock(s.mutex);
                s.sought.push_back({number, words, std::move(a)});
            }
            rt::post_info(*this, "sought");
        });
    });
    // Whether the net is there at all, when a station gave no sound: the directory, a second host of its own, asked for
    // its small statistics (nothing of the person). Any answer is the net's; none within Radio::NetWait is no internet.
    s.radio->asksNet([this, &s] {
        if (!s.probe) {
            const auto host = s.directory.substr(s.directory.find("://") + 3);
            s.probe = std::make_unique<ivx::net::Get>(Agent, std::vector{host}, s.directory.substr(0, s.directory.find(':')));
        }
        s.probe->ask(s.directory + "/json/stats", {}, [this, &s](ivx::net::Answer a) {
            {
                const std::lock_guard lock(s.mutex);
                s.reach.push_back(a.what == ivx::net::Answer::Answered);
            }
            rt::post_info(*this, "reached");
        });
    });
    std::vector<std::string> said;
    auto stored = ivx::plugin::SettingsFile(Name).read(said);
    for (const auto& line : said) rt::process_logger().warn(line);
    std::vector<Station> found;  // station.ID=ADDRESS NAME, a tab, GENRE
    for (const auto& [key, value] : stored) {
        const auto name = value.find(' '), genre = value.find('\t');
        if (key.rfind("station.", 0) != 0 || name == value.npos || genre == value.npos || genre < name) continue;
        Station one{key.substr(8), value.substr(name + 1, genre - name - 1), value.substr(0, name), value.substr(genre + 1)};
        if (outside(one.url)) found.push_back(std::move(one));
    }
    s.radio->remembers(found, words(stored["liked"]), words(stored["lately"]), [&s](const ivx::radio::State& now) {
        std::string lines = "liked=" + line(now.liked) + "\nlately=" + line(now.lately) + "\n";
        for (const auto& one : s.radio->list()) {
            const bool matters = std::count(now.liked.begin(), now.liked.end(), one.id) || std::count(now.lately.begin(), now.lately.end(), one.id);
            if (matters && one.id.rfind("rb-", 0) == 0) lines += "station." + one.id + "=" + one.url + " " + one.name + "\t" + one.genre + "\n";
        }
        const bool done = ivx::plugin::SettingsFile(Name).write(lines);
        if (!done) rt::process_logger().warn("cannot write what is liked and what was heard");
        return done;
    });
    // Whoever begins to listen is told what is: a change while it joined was told to nobody.
    pg_watch<RadioState>([this] { rt::post_info(*this, "listeners"); });
    const ivx::plugin::Identity me{tipc_instance(), Name, s.start, "0.2.7", ivx::plugin::Model};
    s.core = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Core, me);
    s.nina = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Nina, me);
    if (!s.kept->before().empty()) rt::post_info(*this, "again");
    rt::post_info(*this, "tick");
}

void WebRadioPlugin::handle_info(const char* info, WebRadioPluginState& s) {
    const std::string_view what = info;
    if (what == "tick") {
        s.radio->tick();
        rt::process_timers().send_after(1000, *this, "tick");
    } else if (what == "heard") {
        Reading r;
        {
            const std::lock_guard lock(s.mutex);
            if (s.heard.empty()) return;
            r = s.heard.front();
            s.heard.pop_front();
        }
        s.radio->heard(r);
    } else if (what == "again") {  // the process before died while this played
        if (s.radio->state().phase == Phase::Stopped) {
            rt::process_logger().info("plays again after a crash: " + s.kept->before());
            s.radio->resume(s.kept->before());
        }
    } else if (what == "found") {
        std::pair<std::string, ivx::net::Answer> one;
        {
            const std::lock_guard lock(s.mutex);
            if (s.answers.empty()) return;
            one = std::move(s.answers.front());
            s.answers.pop_front();
        }
        const auto& [name, a] = one;
        s.radio->found(name, found(a, name, s));
    } else if (what == "sought") {
        std::optional<WebRadioPluginState::Sought> one;
        {
            const std::lock_guard lock(s.mutex);
            if (s.sought.empty()) return;
            one = std::move(s.sought.front());
            s.sought.pop_front();
        }
        s.radio->sought(one->number, found(one->answer, one->words, s));
    } else if (what == "reached") {
        bool there = false;
        {
            const std::lock_guard lock(s.mutex);
            if (s.reach.empty()) return;
            there = s.reach.front();
            s.reach.pop_front();
        }
        if (!there) rt::process_logger().info("a station gave no sound, and the directory does not answer either: no internet");
        s.radio->reached(there);
    } else if (what == "listeners") {
        broadcast_events_radio_state(whole(s));
    } else if (what.substr(0, 5) == "down:") {  // the audio service: whoever comes next knows no lease of ours
        s.turn->gone();
        s.radio->audioGone();
    }
}

void WebRadioPlugin::handle_cast(const FocusDecision& m, WebRadioPluginState& s) {
    s.radio->decided({m.revision, m.lease, lease(m.state), notice(m.notice), m.reason == FOCUS(Reason, EXPIRED), m.resume, m.reason == FOCUS(Reason, AUDIO_FAILED),
                      m.reason == FOCUS(Reason, USER)});
}

RadioState WebRadioPlugin::handle_call(const RadioNow&, WebRadioPluginState& s) { return whole(s); }

RadioStations WebRadioPlugin::handle_call(const RadioList&, WebRadioPluginState& s) {
    RadioStations m{};
    stamp(m, s);
    list(m, *s.radio, s.radio->list());
    return m;
}

RadioStations WebRadioPlugin::handle_call(const RadioFound&, WebRadioPluginState& s) {
    RadioStations m{};
    stamp(m, s);
    list(m, *s.radio, s.radio->results());
    return m;
}

RadioAnswer WebRadioPlugin::handle_call(const RadioFind& m, WebRadioPluginState& s) {
    const std::string name = m.name;
    if (s.radio->search(name)) {
        askDirectory(s, name, [this, &s, name](ivx::net::Answer a) {
            {
                const std::lock_guard lock(s.mutex);
                s.answers.emplace_back(name, std::move(a));
            }
            rt::post_info(*this, "found");
        });
    }
    return answer({}, s);
}

RadioAnswer WebRadioPlugin::handle_call(const RadioPlay& m, WebRadioPluginState& s) { return answer(s.radio->play(m.station), s); }
RadioAnswer WebRadioPlugin::handle_call(const RadioNext&, WebRadioPluginState& s) { return answer(s.radio->next(), s); }
RadioAnswer WebRadioPlugin::handle_call(const RadioStop&, WebRadioPluginState& s) { return answer(s.radio->stop(), s); }
RadioAnswer WebRadioPlugin::handle_call(const RadioLike& m, WebRadioPluginState& s) { return answer(s.radio->like(m.station, m.on), s); }

}  // namespace system_web_radio
