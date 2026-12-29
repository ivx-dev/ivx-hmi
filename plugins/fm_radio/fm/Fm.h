#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <utility>

// The FM radio (IVX-INF 4.2): what it does when a person, the tuner, the audio service or the time says something. It
// knows no Theia and no socket, nothing here waits, and all calls come from one thread. It is the one owner of the
// tuner: bounds and step are checked here, before the tuner hears of a frequency.
namespace ivx::fm {

using Millis = int64_t;
using Clock = std::function<Millis()>;  // never goes back
using Hz = uint32_t;

// "describeBand() returns a plan ID, min/max/step in integer Hz, supported de-emphasis and capabilities."
struct Band {
    std::string plan;
    Hz least = 0, most = 0, step = 0;
    uint32_t deemphasis_us = 0;
    bool stereo = false, rds = false;  // each only with its own evidence (IVX-INF 4.2, its RTL-SDR row)
    bool holds(Hz hz) const { return hz >= least && hz <= most && (hz - least) % step == 0; }
};
Band europe();  // eu-fm: 87.5 to 108.0 MHz in 100 kHz, 50 us

// ---- the tuner --------------------------------------------------------------------

// What the tuner says, of the session it was asked in. A session ends with each new tune, seek, cancel and loss: what
// is said of an older one is late, and changes nothing.
struct Reading {
    enum What {
        Locked,        // at `hz` there is a station: the answer to a tune, a seek or a snapshot
        NoStation,     // at `hz` there is none, or too weak to be one
        NothingFound,  // a seek went round the band
        Signal,        // what it hears now at `hz`, as often as it hears it
        Lost,          // unplugged, or it failed: every session ends
        Back,          // there again: of no session
    } what = NoStation;
    uint64_t session = 0;
    Hz hz = 0;
    int level = -1;      // 0..100; -1: not measured
    int stereo = -1;     // pilot: 1 locked, 0 mono, -1 not known
    std::string rds;     // the programme service name; empty: none decoded
    bool sound = false;  // demodulated audio comes out of it (not silence)
};

struct Tuner {
    enum Taken { Sent, Unavailable };
    virtual ~Tuner() = default;
    // Each returns at once; what comes of it is a Reading, later.
    virtual Taken tune(Hz hz, uint64_t session) = 0;
    virtual Taken seek(Hz from, int direction, uint64_t session) = 0;  // the next station up (1) or down (-1)
    virtual Taken snapshot(uint64_t session) = 0;  // where it is and what it hears, after it came back
    virtual void cancel(uint64_t session) = 0;     // stops a seek: it answers with where it stopped
    virtual void mute(bool on) = 0;                // its output gate
};

// ---- the audio service (as the web radio has it) --------------------------------------

enum class Lease { Pending, Delayed, Active, Suspended, Revoked, Denied };
enum class Notice { None, Granted, Restored, Loss, LossTransient, LossCanDuck };
enum class Intent { Playing, Stopped, SourceChanged };

struct Asked {
    bool answered = false;
    uint64_t lease = 0;
    Lease state = Lease::Denied;
};
struct Decision {
    uint64_t revision = 0;
    uint64_t lease = 0;
    Lease state = Lease::Pending;
    Notice notice = Notice::None;
    bool expired = false;
    bool resume = false;
    bool failed = false;  // the sound itself did not do it: nobody's no
    bool person = false;  // the person had it ended ("Stop.", said to Nina): as stop()
};

struct Audio {
    virtual ~Audio() = default;
    virtual Asked request() = 0;  // bounded by whoever implements it
    virtual bool renew(uint64_t lease) = 0;  // false: the service does not know it any more
    virtual void release(uint64_t lease) = 0;
    virtual void intent(Intent) = 0;
};

// ---- the radio --------------------------------------------------------------------

enum class Phase { Starting, Tuning, Seeking, Tuned, NoStation, Unavailable };

// A code and no sentence: whoever draws or says it says it in the person's language.
enum class Problem { None, NoStation, NothingFound, TunerGone, TunerUnavailable, OtherSource, AudioNoAnswer, AudioGone, TurnRanOut };

template <class T> struct Known {
    bool valid = false;
    T value{};
};

constexpr int Presets = 6;
struct Stored {  // one profile's presets, as they are kept
    std::string plan;
    std::array<Hz, Presets> hz{};  // 0: empty
};

struct State {
    uint64_t revision = 1;  // rises with every change since this start
    uint64_t tuning = 1;    // rises with every tune, seek, answer of the tuner and profile: a request names the one it saw
    Phase phase = Phase::Starting;
    Hz confirmed = 0;  // what the tuner said it is at, with a station there; 0: none
    Hz pending = 0;    // asked for, not answered: drawn as pending, never as tuned
    Known<int> level;
    Known<bool> stereo;
    Known<std::string> rds;
    bool wanted = false;   // the person's last word: play
    bool audible = false;  // a station, the turn, the gate open, and sound heard since
    Problem problem = Problem::None;
    std::string profile;
    std::array<Hz, Presets> presets{};
};

enum class Reason { Pending, Done, Invalid, Stale, Conflict, Refused, Busy, Unavailable, NotKept };
struct Answer {
    Reason reason = Reason::Done;
    uint64_t tuning = 0;  // the state's, after it
};

class Fm {
public:
    static constexpr Millis Expire = 3000;  // what the tuner heard is good this long
    static constexpr Millis Renew = 10000;  // a lease lives 30 s
    static constexpr int Remembered = 32;   // requests whose answer is kept, by their id

    // `keep`: the presets of the current profile, false if they were not kept. `told`: every change, once.
    Fm(Band band, Tuner& tuner, Audio& audio, Clock clock, std::function<bool(const Stored&)> keep,
       std::function<void(const State&)> told);

    const Band& band() const { return band_; }
    const State& state() const { return state_; }

    // A request with an id is done once: the same id again returns what it returned, with other arguments it is a
    // conflict. `expected`: the state's `tuning` the request was made at; 0 for none.
    Answer tune(Hz hz, const std::string& id = {}, uint64_t expected = 0);
    Answer seek(int direction, const std::string& id = {}, uint64_t expected = 0);
    Answer cancelSeek();
    Answer savePreset(int slot, const std::string& id = {}, uint64_t expected = 0);
    Answer recallPreset(int slot, const std::string& id = {}, uint64_t expected = 0);
    Answer play();
    Answer stop();
    // Another person's presets: those of another band plan are dropped, every request before is stale.
    void profile(const std::string& name, const Stored& presets);

    void heard(const Reading& reading);  // of the tuner
    void decided(const Decision& decision);
    void audioGone();
    void tick();  // as often as the node likes: expiry and renewal

private:
    Answer once(const std::string& id, const std::string& args, uint64_t expected, const std::function<Answer()>& act);
    Answer dispatch(Hz hz);
    void leave();  // the station is left: the gate shut, what was heard of it gone
    void forget();
    void locked(const Reading& r);
    void open();
    void shut();
    bool take(const Reading& r);
    void endTurn(Problem why);
    void changed();
    Answer now(Reason why) const { return {why, state_.tuning}; }

    const Band band_;
    Tuner& tuner_;
    Audio& audio_;
    const Clock clock_;
    const std::function<bool(const Stored&)> keep_;
    const std::function<void(const State&)> told_;
    State state_;
    uint64_t session_ = 0;
    Millis heardAt_ = 0, renewedAt_ = 0;
    std::deque<std::pair<std::string, std::pair<std::string, Answer>>> done_;  // id, (its arguments, its answer)
    enum class Turn { None, Asked, Mine, Suspended } turn_ = Turn::None;
    uint64_t lease_ = 0, decisionRevision_ = 0;
    bool sound_ = false, gate_ = false;
};

const char* name(Phase);
const char* name(Problem);
const char* name(Reason);

}  // namespace ivx::fm
