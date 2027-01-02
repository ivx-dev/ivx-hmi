#pragma once

#include "Directory.h"
#include "Stations.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

// The internet radio: what it does when a person, the audio service, its player
// or the time says something. It knows no Theia and no socket, and nothing here
// waits. All calls come from one thread.
namespace ivx::radio {

using Millis = int64_t;
using Clock = std::function<Millis()>;  // never goes back

enum class Phase { Stopped, Waiting, Starting, Playing, Paused };

// What it waits for in Waiting, as the audio service told it: its turn is being arranged, another sound has it, or the
// service itself went away.
enum class Waits { Nothing, Turn, OtherSound, CarsSound };

// What went wrong last. A code and no sentence: the view and Nina say it in the
// person's language.
enum class Problem {
    None,
    DidNotPlay, StoppedAtOnce, NoSound, StoppedPlaying, WentQuiet,  // the station's
    NoOtherStation,
    PlayerNotReachable, PlayerNoAnswer, PlayerRefused,
    OtherSource, AudioNoAnswer, AudioGone, TurnRanOut,
    NoSuchStation, NothingPlays, NotKept,  // in an answer; NoSuchStation in the state too, when a name was not found
    NoInternet,  // a station gave no sound, and the net does not answer either: it plays again by itself when it does
};

// Offline: the directory did not answer, only the radio's own were looked through.
enum class Search { None, Searching, Done, Offline };

struct State {
    uint64_t revision = 1;  // rises with every change since this start
    Phase phase = Phase::Stopped;
    Waits waits = Waits::Nothing;  // only in Waiting
    std::string station, name;
    bool wanted = false;  // what the person asked last: true is playing
    Problem problem = Problem::None;
    std::string about;  // the name of the station the problem is about
    std::string before;  // the station heard before this one, its id
    std::vector<std::string> liked;   // ids, in the order they were liked
    std::vector<std::string> lately;  // ids of those that were heard, the last one first
    std::string query;                // the name that was looked for last
    Search search = Search::None;
};

enum class Reason { Ok, Refused, Invalid, NoSuch };
struct Answer {
    Reason reason = Reason::Ok;
    Problem problem = Problem::None;
};

// ---- the player ----------------------------------------------------------------

// What the player says of the start numbered `start`.
struct Reading {
    enum What { Status, Refused, NotReachable } what = Status;
    uint64_t start = 0;
    bool playing = false;   // it is in its state "play"
    bool decoding = false;  // sound comes out of the stream
    bool failed = false;    // it reports an error, or would not take the station
    bool fresh = false;     // from a connection newer than the start: the player began anew
    std::optional<double> elapsed = {};
};

struct Player {
    enum Taken { Sent, NotReachable, BadAddress };
    virtual ~Player() = default;
    // Each returns at once. What comes of it is a Reading, later.
    virtual Taken play(const std::string& url, uint64_t start) = 0;
    virtual void read(uint64_t start) = 0;
    virtual void stop() = 0;
};

// ---- the audio service -----------------------------------------------------------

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
    bool expired = false;  // revoked because it was not renewed
    bool resume = false;
    bool failed = false;  // the sound itself did not do it: nobody's no
    bool person = false;  // the person had it ended ("Stop.", said to Nina): as a press on stop
};

struct Audio {
    virtual ~Audio() = default;
    virtual Asked request() = 0;           // bounded by whoever implements it
    virtual bool renew(uint64_t lease) = 0;  // false: the service does not know it any more
    virtual void release(uint64_t lease) = 0;
    virtual void intent(Intent) = 0;
};

// ---- the radio -------------------------------------------------------------------

class Radio {
public:
    static constexpr Millis Settle = 8000;  // how long a station may take to give sound
    static constexpr Millis Watch = 4000;   // how often one that plays is looked at
    static constexpr Millis Renew = 10000;  // a lease lives 30 s
    static constexpr Millis Return = 30000;  // so long an audio service that went away is waited for
    static constexpr Millis Rest = 3000;     // a station that ended is begun once more after this,
    static constexpr Millis Once = 60000;    // and not a second time within this

    // `told`: every change, once.
    Radio(Player& player, Audio& audio, Clock clock, std::function<void(const State&)> told,
          std::vector<Station> list = stations());

    Answer play(std::string_view words);
    // The station that played before a crash of the process: played again. While it gives no sound for its own part (the
    // network may still be coming), it is tried again after 1 s, twice as long each time, never more than a minute
    // (common/net/Backoff.h), with no problem shown, until ResumeFor after this call. Then it is shown stopped, with no
    // problem: the person chooses. Whatever the person asks ends it.
    static constexpr Millis ResumeFor = 120000;
    Answer resume(std::string_view id);
    Answer next();
    Answer stop();
    Answer like(std::string_view words, bool on);

    // What was liked and heard before this start, without the stations that are gone; `found` are those of them that a person had
    // found. And who writes down each change of it. False: it was not written, and a like is not taken then.
    void remembers(const std::vector<Station>& found, const std::vector<std::string>& liked, const std::vector<std::string>& lately,
                   std::function<bool(const State&)> keep);

    // A search by name: search() at its begin; false, and nobody is to be asked, when there is no telling word in it. Then found():
    // what the directory answered, or none. A station found is played and liked by its id, and is then one of the radio's
    // stations, after its own: MostStations, and the one that was not liked and not heard for longest goes.
    static constexpr size_t MostStations = 16;
    bool search(std::string_view name);
    void found(std::string_view name, const std::optional<std::vector<Station>>& directory);
    const std::vector<Station>& results() const { return results_; }

    // play() with words that name no station and have a telling word: the directory is asked (`ask`, the plugin's) and
    // the first one found is played, apart from the search above. Until then it is Starting (Waiting, Paused: as its turn
    // is), with the words for a name and no station; what sounded goes on. Nothing found (NoSuchStation), or no answer
    // within SeekWait (NoInternet): what played before is the radio's station again, else it is stopped; the problem is
    // in the state, its `about` the words. A late answer, or one of a search that something else ended, changes nothing.
    static constexpr Millis SeekWait = 8000;
    void asksDirectory(std::function<void(uint64_t seek, const std::string& words)> ask) { askDirectory_ = std::move(ask); }
    void sought(uint64_t seek, const std::optional<std::vector<Station>>& directory);

    // With no internet a station gives no sound, and it is no fault of the station's (2 January 2027, offline: "No sound
    // from … · choose another" sent the person to stations that could not play either). When a station's trouble ends it,
    // the net is asked once (`ask`, the plugin's: a second host, the directory); not answered within NetWait, or
    // answered no, the problem is NoInternet, the station is not set aside, and the net is asked again every NetAgain:
    // when it answers, that station plays again by itself (resume). It answers at once: the station's own words stay.
    // Whatever the person asks ends the waiting.
    static constexpr Millis NetWait = 3000, NetAgain = 30000;
    void asksNet(std::function<void()> ask) { askNet_ = std::move(ask); }
    void reached(bool there);

    void tick();  // once a second
    void heard(const Reading& reading);
    void decided(const Decision& decision);
    void audioGone();

    const State& state() const { return state_; }
    const std::vector<Station>& list() const { return list_; }
    bool aside(const Station& s) const { return aside_.count(s.id) != 0; }

private:
    enum class Turn { None, Asked, Mine, Suspended };

    const Station* known(std::string_view words);
    const Station* add(const Station& s);
    std::optional<Answer> askTurn();
    Answer seek(std::string_view words);
    void seekEnds(Problem why);
    void choose(const Station& s, Phase phase);
    Answer begin(const Station& s);
    const Station* following() const;
    void silent(Problem why);
    void ended();
    void comeBack();
    void waits(Lease told);
    Answer end(Problem why, std::string about = {});
    void granted();
    void changed();
    void resumeEnds(Problem why);
    static bool stationsOwn(Problem why);  // the station's own trouble
    void lookForNet(const std::string& station);

    // resume(): when it began, how often the station failed since, and when it is tried again.
    std::optional<Millis> resuming_, resumeAt_;
    std::string resumed_;
    int resumeFailures_ = 0;

    Player& player_;
    Audio& audio_;
    Clock clock_;
    std::function<void(const State&)> told_;
    std::function<bool(const State&)> keep_ = [](const State&) { return true; };
    std::vector<Station> list_;
    const size_t own_;  // so many of the list are the radio's own
    std::vector<Station> results_;
    State state_;

    struct Seek {
        uint64_t number = 0;
        std::string words, was;  // `was`: the station before, empty when there was none
        bool sounds = false;     // that one still sounds: the player was not told anything since
        Millis since = 0;
    };
    std::optional<Seek> seek_;  // a name that play() looks for
    uint64_t seeks_ = 0;
    std::function<void(uint64_t, const std::string&)> askDirectory_;

    std::set<std::string> aside_;  // gave no sound: `next` passes them by
    std::string heard_, prior_;    // the last two that gave sound
    std::string left_;             // the station `next` left: it never brings it back
    bool pick_ = false;            // the person's own choice: warned about, not swapped
    size_t tried_ = 0;             // stations tried by this `next`

    Turn turn_ = Turn::None;
    uint64_t lease_ = 0, revision_ = 0;
    Millis renewed_ = 0;

    Millis since_ = 0;     // this start, or the last look
    uint64_t start_ = 0;  // counts what the player was told to play
    bool asked_ = false;  // the player was asked how it is, and has not said
    int quiet_ = 0;       // looks in a row that found no sound
    std::optional<double> elapsed_;

    std::optional<Millis> gone_;     // since when the audio service is away, or has not given the turn that was the radio's
    std::optional<Millis> rests_;    // the station ended by itself: until when it is left alone
    std::optional<Millis> retried_;  // when that was last
    bool second_ = false;            // this start is the one after it

    std::function<void()> askNet_;   // asksNet
    std::optional<Millis> netAsked_;  // the net was asked then, and has not answered
    std::optional<Millis> netAt_;     // when it is asked again, while a station waits for it
    std::string netFor_;              // the station whose trouble asked it
    std::string offline_;             // the station that plays again when the net answers
    std::vector<std::string> asideAsked_;  // set aside while the net was asked: no fault of theirs if it is gone
};

}  // namespace ivx::radio
