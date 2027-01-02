// The radio against a player and an audio service made here, on a clock of the
// test. The first part is the behaviour of Nina Live's module (nina-radio-plugin
// 3c3c870, plugin_test.go), case by case; F1 to F6 are its faults, not copied.
#include "Radio.h"

#include "Backoff.h"

#include <cstdio>
#include <cstdlib>
#include <deque>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

using namespace ivx::radio;

namespace {

// A station behaves by its address: ok, dead (an error), silent (plays, nothing
// decoded), stops, quiet (no sound after two looks).
struct FakePlayer : Player {
    bool there = true, hung = false, restarted = false;
    bool offline = false;  // no network: every station is as a dead one
    std::string url;
    bool on = true;  // it may play from before
    int looks = 0, plays = 0, stops = 0;
    std::deque<Reading> said;

    Taken play(const std::string& to, uint64_t) override {
        if (to.find('\n') != to.npos) return BadAddress;
        if (!there) return NotReachable;
        url = to;
        on = true;
        looks = 0;
        ++plays;
        return Sent;
    }
    void stop() override { on = false; ++stops; }
    void read(uint64_t start) override {
        ++looks;
        Reading r;
        r.start = start;
        r.fresh = restarted;
        if (!there) r.what = Reading::NotReachable;
        const bool dead = url == "dead" || offline;
        r.playing = on && !restarted && !dead && url != "stops";
        r.failed = dead;
        r.decoding = r.playing && url != "silent" && !(url == "quiet" && looks > 2);
        if (r.playing) r.elapsed = url == "stuck" ? 5 : looks;
        said.push_back(r);
    }
};

struct FakeAudio : Audio {
    bool answers = true, knows = true;
    Lease turn = Lease::Pending;
    std::string ops;
    uint64_t lease = 0;
    int renewals = 0;
    Intent wish = Intent::Stopped;

    void op(const char* o) { ops += (ops.empty() ? "" : "|") + std::string(o); }
    Asked request() override {
        op("ask");
        return {answers, ++lease, turn};
    }
    bool renew(uint64_t l) override {
        CHECK(l == lease);
        ++renewals;
        return knows;
    }
    void release(uint64_t l) override {
        CHECK(l == lease);
        op("release");
    }
    void intent(Intent i) override {
        wish = i;
        op(i == Intent::Playing ? "playing" : i == Intent::Stopped ? "stopped" : "changed");
    }
};

struct Rig {
    Millis now = 1'000'000;
    FakePlayer player;
    FakeAudio audio;
    std::vector<State> told;
    uint64_t revision = 0;
    Radio radio;

    explicit Rig(std::vector<std::string> kinds)
        : radio(player, audio, [this] { return now; }, [this](const State& s) { told.push_back(s); }, named(kinds)) {}

    static std::vector<Station> named(const std::vector<std::string>& kinds) {
        std::vector<Station> list;
        for (const auto& k : kinds) {
            const std::string id(1, char('a' + list.size()));
            list.push_back({id, "Station " + id, k, ""});
        }
        return list;
    }
    void deliver() {
        for (; !player.hung && !player.said.empty(); player.said.pop_front()) radio.heard(Reading(player.said.front()));
    }
    void ticks(int n) {
        for (; n > 0; --n) {
            now += 1000;
            radio.tick();
            deliver();
        }
    }
    void decide(Lease state, Notice notice = Notice::None, bool resume = false, bool expired = false) {
        radio.decided({++revision, audio.lease, state, notice, expired, resume});
    }
    void grant() { decide(Lease::Active, Notice::Granted); }
    void pause() { decide(Lease::Suspended, Notice::LossTransient); }
    void resume(bool go) { decide(Lease::Active, Notice::Restored, go); }
    // Asked for, its turn given, and heard.
    void playing(const char* what) {
        CHECK(radio.play(what).reason == Reason::Ok);
        grant();
        ticks(1);
        CHECK(phase() == Phase::Playing);
    }
    Phase phase() const { return radio.state().phase; }
    const State& state() const { return radio.state(); }
    bool stopped(Problem why, const char* about = "") const {
        const auto& s = state();
        return s.phase == Phase::Stopped && s.problem == why && s.about == about && s.station.empty() && s.name.empty() &&
               !s.wanted && !player.on;
    }
};

void theModule() {
    {
        Rig r({"ok", "ok"});
        CHECK(r.radio.play("Station A").reason == Reason::Ok);
        CHECK(r.phase() == Phase::Waiting);
        r.grant();
        CHECK(r.phase() == Phase::Starting && r.state().station == "a" && r.state().wanted);
        r.ticks(1);
        CHECK(r.phase() == Phase::Playing && r.state().problem == Problem::None && r.player.url == "ok");
        const auto revision = r.state().revision;
        CHECK(r.radio.stop().reason == Reason::Ok);
        CHECK(r.stopped(Problem::None) && r.state().revision == revision + 1);
        CHECK(r.told.size() + 1 == r.state().revision && r.told.back().phase == Phase::Stopped);
        for (size_t i = 0; i < r.told.size(); ++i) CHECK(r.told[i].revision == i + 2);
        const auto a = r.radio.play("Nonexistent FM");
        CHECK(a.reason == Reason::NoSuch && a.problem == Problem::NoSuchStation);
        CHECK(r.radio.play(" ").reason == Reason::Invalid && r.told.size() + 1 == r.state().revision);
        CHECK(r.state().revision == revision + 1 && r.player.plays == 1);
    }
    std::puts("PASS a station plays when it is heard");

    for (const auto& [kind, why] : {std::pair{"dead", Problem::DidNotPlay}, {"silent", Problem::NoSound},
                                    {"stops", Problem::StoppedAtOnce}}) {
        Rig r({kind, "ok"});
        r.radio.play("a");
        r.grant();
        if (why == Problem::NoSound) {
            r.ticks(7);
            CHECK(r.phase() == Phase::Starting);
        }
        r.ticks(1);
        CHECK(r.stopped(why, "Station a") && r.radio.aside(r.radio.list()[0]) && r.player.plays == 1);
        CHECK(r.audio.ops == "ask|playing|stopped|release");
    }
    std::puts("PASS the person's own pick that gives no sound is said, not swapped");

    {
        Rig r({"ok", "dead", "ok"});
        CHECK(r.radio.next().problem == Problem::NothingPlays && r.told.empty());
        r.playing("a");
        CHECK(r.radio.next().reason == Reason::Ok);
        r.ticks(2);
        CHECK(r.phase() == Phase::Playing && r.state().station == "c" && r.state().problem == Problem::None);
        r.radio.next();  // past b, which is aside, to a: not the one just left
        r.ticks(1);
        CHECK(r.phase() == Phase::Playing && r.state().station == "a");

        Rig two({"ok", "dead"});
        two.playing("a");
        two.radio.next();
        two.ticks(2);
        CHECK(two.stopped(Problem::NoOtherStation) && two.player.plays == 2);
        two.playing("a");  // the only one left: next has nowhere to go
        CHECK(two.radio.next().problem == Problem::NoOtherStation && two.stopped(Problem::NoOtherStation));

        Rig none({"ok", "dead", "dead", "dead"});
        none.playing("a");
        none.radio.next();
        none.ticks(5);
        CHECK(none.stopped(Problem::NoOtherStation) && none.player.plays == 4);
    }
    {
        Rig r({"ok", "ok", "ok"});
        r.playing("b");
        r.radio.next();
        CHECK(r.state().station == "c");  // the one after it, not the first
    }
    std::puts("PASS next gives way past a station that does not play, and never back");

    {
        Rig r({"ok"});
        r.player.there = false;
        r.radio.play("a");
        r.grant();
        CHECK(r.stopped(Problem::PlayerNotReachable) && !r.radio.aside(r.radio.list()[0]));
        r.player.there = true;
        r.playing("a");
        r.player.there = false;
        r.ticks(4);
        CHECK(r.stopped(Problem::PlayerNotReachable) && !r.radio.aside(r.radio.list()[0]));
    }
    std::puts("PASS a player that is not there sets no station aside");

    for (const char* kind : {"quiet", "stuck"}) {  // nothing decoded; its time stands still
        Rig r({kind});
        r.playing("a");
        r.ticks(4);
        CHECK(r.phase() == Phase::Playing);
        r.ticks(4);
        CHECK(r.phase() == Phase::Playing);
        r.ticks(4);
        CHECK(r.stopped(Problem::WentQuiet, "Station a"));
    }
    {
        Rig r({"ok"});
        r.playing("a");
        r.ticks(60);
        CHECK(r.phase() == Phase::Playing && r.player.looks == 1 + 15);  // one look each 4 s
        for (const char* now : {"silent", "ok", "silent", "ok"}) {  // a gap, sound again
            r.player.url = now;
            r.ticks(4);
            CHECK(r.phase() == Phase::Playing);
        }
        r.player.url = "stops";
        r.ticks(4);
        CHECK(r.phase() == Phase::Starting && !r.player.on);  // once more: afterItsEnd()
    }
    std::puts("PASS a station that goes quiet while it plays");

    {
        const auto& list = stations();
        for (const char* words : {"Swiss Jazz", "the radio swiss jazz", "Radio Swiss Jazz!", "swiss-jazz", " swiss-jazz\n"})
            CHECK(find(list, words) && find(list, words)->id == "swiss-jazz");
        CHECK(find(list, "Radio Paradise")->id == "radio-paradise");
        for (const char* words : {"jazz", "radio", "", "BBC Radio 4"}) CHECK(!find(list, words));
    }
    std::puts("PASS a name without its general words names a station");

    {
        Rig r({"ok", "dead", "ok"});
        r.playing("a");
        CHECK(r.audio.ops == "ask|playing");
        r.radio.next();
        r.ticks(3);
        CHECK(r.state().station == "c" && r.audio.ops == "ask|playing|changed|playing|changed|playing");
        r.radio.stop();
        CHECK(r.audio.ops == "ask|playing|changed|playing|changed|playing|stopped|release");
        r.radio.stop();  // nothing is held: nothing is given back
        CHECK(r.audio.ops == "ask|playing|changed|playing|changed|playing|stopped|release");
    }
    {
        Rig r({"ok", "ok"});
        r.radio.play("a");
        CHECK(r.phase() == Phase::Waiting && r.state().waits == Waits::Turn);  // no other sound is claimed
        const auto told = r.told.size();
        r.decide(Lease::Pending);
        CHECK(r.told.size() == told);  // nothing new
        r.decide(Lease::Delayed);
        CHECK(r.state().waits == Waits::OtherSound && r.told.size() == told + 1);
        r.radio.play("b");
        CHECK(r.state().waits == Waits::OtherSound && r.state().station == "b");
        r.decide(Lease::Pending);
        CHECK(r.state().waits == Waits::Turn);
        r.grant();
        CHECK(r.phase() == Phase::Starting && r.state().waits == Waits::Nothing);
        r.pause();
        CHECK(r.phase() == Phase::Paused && r.state().waits == Waits::Nothing);

        Rig late({"ok"});
        late.audio.turn = Lease::Delayed;  // said in the answer itself
        late.radio.play("a");
        CHECK(late.state().waits == Waits::OtherSound);
        late.radio.stop();
        CHECK(late.state().waits == Waits::Nothing);
    }
    std::puts("PASS what it waits for is what the audio service told, and no guess");
    std::puts("PASS it asks for its turn once, keeps it on next and gives it back");

    {
        Rig r({"ok"});
        r.radio.play("a");
        r.decide(Lease::Delayed);
        r.ticks(20);
        CHECK(r.phase() == Phase::Waiting && r.state().station == "a" && r.player.plays == 0);
        CHECK(r.state().waits == Waits::OtherSound);
        r.decide(Lease::Denied);
        CHECK(r.state().waits == Waits::Nothing);
        CHECK(r.stopped(Problem::OtherSource) && r.audio.ops == "ask");
        r.audio.turn = Lease::Denied;
        CHECK(r.radio.play("a").problem == Problem::OtherSource && r.stopped(Problem::OtherSource));
        r.radio.stop();
        CHECK(r.audio.ops == "ask|ask");
        r.audio.answers = false;
        CHECK(r.radio.play("a").problem == Problem::AudioNoAnswer && r.stopped(Problem::AudioNoAnswer));
        CHECK(r.player.plays == 0);
    }
    std::puts("PASS it waits for its turn, and says why it has none");

    {
        Rig r({"ok", "ok"});
        r.playing("b");
        r.decide(Lease::Active, Notice::LossCanDuck);
        r.decide(Lease::Active, Notice::Restored);
        CHECK(r.phase() == Phase::Playing && r.player.on && r.player.plays == 1);
        r.pause();
        CHECK(r.phase() == Phase::Paused && r.state().station == "b" && r.state().wanted && !r.player.on);
        r.ticks(20);
        r.decide(Lease::Pending);
        CHECK(r.phase() == Phase::Paused);
        r.resume(true);
        CHECK(r.phase() == Phase::Starting && r.player.on && r.player.plays == 2);
        r.ticks(1);
        r.pause();
        r.resume(false);
        CHECK(r.stopped(Problem::None) && r.audio.ops == "ask|playing|playing|stopped|release");
        r.playing("a");
        r.decide(Lease::Revoked, Notice::Loss);
        CHECK(r.stopped(Problem::OtherSource) && r.audio.ops == "ask|playing|playing|stopped|release|ask|playing");
        r.playing("a");
        r.decide(Lease::Revoked, Notice::Loss, false, true);
        CHECK(r.stopped(Problem::TurnRanOut));
        r.playing("a");
        r.pause();
        r.radio.audioGone();
        CHECK(r.stopped(Problem::AudioGone));
        const auto revision = r.state().revision;
        r.radio.audioGone();
        r.ticks(40);
        CHECK(r.state().revision == revision);
    }
    std::puts("PASS paused by the car it stops, and starts again when resumed");

    {
        Rig r({"ok"});
        r.player.hung = true;  // it opens the station and says nothing meanwhile
        r.radio.play("a");
        r.grant();
        r.ticks(5);
        CHECK(r.phase() == Phase::Starting && r.state().problem == Problem::None && r.player.looks == 1);
        r.player.hung = false;
        r.deliver();
        CHECK(r.phase() == Phase::Playing);
        r.player.hung = true;
        r.ticks(7);
        CHECK(r.phase() == Phase::Playing);
        r.ticks(1);
        CHECK(r.stopped(Problem::PlayerNoAnswer) && !r.radio.aside(r.radio.list()[0]));

        Rig never({"ok"});
        never.player.hung = true;
        never.radio.play("a");
        never.grant();
        never.ticks(7);
        CHECK(never.phase() == Phase::Starting);
        never.ticks(1);
        CHECK(never.stopped(Problem::PlayerNoAnswer) && !never.radio.aside(never.radio.list()[0]));
        never.player.hung = false;
        never.deliver();  // its answer, after the end
        CHECK(never.stopped(Problem::PlayerNoAnswer));

        Rig refused({"ok", "ok"});
        refused.radio.play("a");
        refused.grant();
        refused.radio.heard({Reading::Status, 1, false, false, true});
        CHECK(refused.stopped(Problem::DidNotPlay, "Station a") && refused.radio.aside(refused.radio.list()[0]));
        refused.radio.play("b");
        refused.grant();
        refused.radio.heard({Reading::Refused, 2});
        CHECK(refused.stopped(Problem::PlayerRefused) && !refused.radio.aside(refused.radio.list()[1]));
    }
    std::puts("PASS a late start is under way, not failed; a player that never answers is the player's fault");

    {
        Rig r({"x\nclear"});
        r.radio.play("a");
        r.grant();
        CHECK(r.stopped(Problem::DidNotPlay, "Station a") && r.player.plays == 0);
    }
    std::puts("PASS an address with a line's end plays nothing");
}

void itsFaults() {
    for (const bool byNext : {true, false}) {
        Rig r({"ok", "ok"});
        r.playing("a");
        r.pause();
        const auto a = byNext ? r.radio.next() : r.radio.play("b");
        r.ticks(3);
        CHECK(a.reason == Reason::Ok && r.phase() == Phase::Paused && r.state().station == "b" && r.player.plays == 1);
        CHECK(r.audio.ops == "ask|playing");  // "changed" would end the suspended turn
        r.resume(true);
        CHECK(r.phase() == Phase::Starting && r.player.plays == 2);
    }
    std::puts("PASS F1 next and play while the car has paused it: the new station, still paused");

    {
        Rig r({"ok"});
        CHECK(!r.player.on && r.player.stops == 1 && r.told.empty());
    }
    std::puts("PASS F2 a new start stops what the player still plays");

    // F3 is in stopped(): whenever the radio stops, the player was told so.

    {
        Rig r({"ok"});
        r.player.there = false;
        r.radio.play("a");
        r.grant();
        CHECK(!r.state().wanted && r.state().problem == Problem::PlayerNotReachable);
        r.radio.stop();
        CHECK(r.state().problem == Problem::None);
    }
    std::puts("PASS F4 a failure ends the wish; the person's stop clears the problem");

    {
        Rig r({"dead", "ok"});
        r.radio.play("a");
        r.grant();
        r.ticks(1);
        CHECK(r.radio.aside(r.radio.list()[0]));
        r.radio.play("a");
        r.grant();
        CHECK(r.radio.aside(r.radio.list()[0]));  // not on a promise
        r.player.url = "ok";
        r.ticks(1);
        CHECK(r.phase() == Phase::Playing && !r.radio.aside(r.radio.list()[0]));
    }
    std::puts("PASS F5 a station that is heard again is not aside any more");

    {
        Rig r({"ok", "ok"});
        r.playing("a");
        r.radio.next();  // not heard yet
        r.pause();
        CHECK(r.audio.wish == Intent::Playing);  // so the car says: go on
        r.resume(true);
        r.ticks(1);
        CHECK(r.phase() == Phase::Playing && r.state().station == "b");
    }
    std::puts("PASS F6 paused by the car before the station is heard: it goes on afterwards");
}

void more() {
    {
        Rig r({"ok", "ok"});
        r.radio.play("a");
        CHECK(r.radio.play("b").reason == Reason::Ok);
        CHECK(r.phase() == Phase::Waiting && r.state().station == "b" && r.player.plays == 0 && r.audio.ops == "ask");
        r.radio.next();
        CHECK(r.phase() == Phase::Waiting && r.state().station == "a" && r.player.plays == 0);
        r.grant();
        CHECK(r.phase() == Phase::Starting && r.state().station == "a" && r.player.plays == 1);

        Rig one({"ok"});
        one.radio.play("a");
        const auto revision = one.state().revision;
        CHECK(one.radio.next().problem == Problem::NoOtherStation);
        CHECK(one.phase() == Phase::Waiting && one.state().revision == revision);
        CHECK(one.radio.next().problem == Problem::NoOtherStation);
        one.grant();
        CHECK(one.phase() == Phase::Starting);
    }
    std::puts("PASS another station while it waits: one turn, asked once");

    {
        Rig r({"ok"});
        r.playing("a");
        r.radio.decided({9, r.audio.lease, Lease::Active, Notice::LossCanDuck});
        r.radio.decided({8, r.audio.lease, Lease::Revoked, Notice::Loss});
        CHECK(r.phase() == Phase::Playing);
        r.radio.decided({10, r.audio.lease + 1, Lease::Revoked, Notice::Loss});
        CHECK(r.phase() == Phase::Playing);
        r.radio.decided({10, r.audio.lease, Lease::Revoked, Notice::Loss});
        CHECK(r.stopped(Problem::OtherSource));
        r.revision = 0;  // a new service counts anew
        r.playing("a");
    }
    std::puts("PASS an old decision, or one for another lease, changes nothing");

    // "Stop.", said to Nina: the audio service ends the turn for the person. As after a press on stop.
    const auto byNina = [](Rig& r) { r.radio.decided({++r.revision, r.audio.lease, Lease::Revoked, Notice::Loss, false, false, false, true}); };
    {
        Rig pressed({"ok"}), told({"ok"});
        pressed.playing("a");
        pressed.radio.stop();
        told.playing("a");
        byNina(told);
        CHECK(pressed.stopped(Problem::None) && told.stopped(Problem::None) && told.state().before == pressed.state().before);
        CHECK(told.audio.ops == "ask|playing");  // the turn is gone already
        told.ticks(40);
        CHECK(told.stopped(Problem::None) && told.player.plays == 1);
        told.playing("a");  // and Play plays
        told.pause();       // under a call, too
        byNina(told);
        CHECK(told.stopped(Problem::None));
        told.radio.play("a");  // and before its turn came
        told.decide(Lease::Delayed);
        byNina(told);
        CHECK(told.stopped(Problem::None) && told.state().waits == Waits::Nothing);
        told.player.offline = true;
        told.radio.resume("a");
        told.grant();
        byNina(told);
        told.player.offline = false;
        told.ticks(40);
        CHECK(told.stopped(Problem::None));
    }
    std::puts("PASS stopped by the person through Nina it is stopped as by a press, and no other source is named");
    {
        Rig r({"ok"});
        r.playing("a");
        r.decide(Lease::Active, Notice::LossCanDuck);  // Nina speaks
        CHECK(r.phase() == Phase::Playing && r.state().problem == Problem::None && r.player.on);
        r.decide(Lease::Active, Notice::Restored);
        CHECK(r.phase() == Phase::Playing && r.state().problem == Problem::None && r.player.plays == 1);
        r.decide(Lease::Revoked, Notice::Loss);  // a film takes it
        CHECK(r.stopped(Problem::OtherSource));
    }
    std::puts("PASS Nina speaking is no loss, and a source that takes the turn is named");

    {
        Rig r({"ok", "silent"});
        r.playing("a");
        r.radio.next();
        r.player.said.push_back({Reading::Status, 1, false, false, true});  // still about the first
        r.deliver();
        CHECK(r.phase() == Phase::Starting && r.state().station == "b");
    }
    std::puts("PASS what the player says of an earlier station is not taken for this one's");

    {
        Rig r({"ok"});
        r.playing("a");
        r.player.restarted = true;
        r.ticks(4);
        CHECK(r.stopped(Problem::PlayerNotReachable) && !r.radio.aside(r.radio.list()[0]));
    }
    std::puts("PASS a player that began anew: its fault, not the station's");

    {
        Rig r({"ok", "ok", "dead", "ok"});
        r.playing("a");
        CHECK(r.state().before.empty());
        r.radio.play("b");
        CHECK(r.state().before == "a");
        r.ticks(1);
        CHECK(r.phase() == Phase::Playing && r.state().before == "a");
        r.radio.play("b");  // the same again is no other station
        r.ticks(1);
        CHECK(r.state().before == "a");
        r.radio.next();     // "c" gives no sound, so "d"
        r.ticks(2);
        CHECK(r.state().station == "d" && r.state().before == "b");
        r.radio.stop();
        CHECK(r.state().before == "b");
        CHECK(r.radio.play(r.state().before).reason == Reason::Ok && r.state().before == "d");
    }
    std::puts("PASS the station before is the last other one that was heard");

    {
        Rig r({"ok"});
        r.radio.play("a");
        r.ticks(25);  // it renews while it waits, too
        CHECK(r.audio.renewals == 2 && r.phase() == Phase::Waiting);
        r.grant();
        r.ticks(20);
        CHECK(r.audio.renewals == 4 && r.phase() == Phase::Playing);
        r.audio.knows = false;
        r.ticks(10);
        CHECK(r.stopped(Problem::TurnRanOut));
        r.ticks(60);
        CHECK(r.audio.renewals == 5);
    }
    std::puts("PASS it renews its turn every 10 s, and stops when it has none");

    {
        Rig r({"ok", "ok", "ok"});
        using Ids = std::vector<std::string>;
        bool writes = true;
        State kept;
        r.radio.remembers({}, {"c", "gone", "c"}, {"b"}, [&](const State& s) { return writes && (kept = s, true); });
        CHECK(r.state().liked == Ids{"c"} && r.state().lately == Ids{"b"});  // no longer in the list, and twice
        const auto was = r.state().revision;
        CHECK(r.radio.like("a", true).reason == Reason::Ok && kept.liked == (Ids{"c", "a"}) && r.state().revision == was + 1);
        CHECK(r.radio.like("a", true).reason == Reason::Ok && r.state().revision == was + 1);
        CHECK(r.radio.like("c", false).reason == Reason::Ok && r.state().liked == Ids{"a"});
        CHECK(r.radio.like("no such", true).problem == Problem::NoSuchStation && r.radio.like(" ", true).reason == Reason::Invalid);
        writes = false;
        CHECK(r.radio.like("a", false).problem == Problem::NotKept && r.state().liked == Ids{"a"} && r.state().revision == was + 2);
        writes = true;
        r.radio.play("a");
        CHECK(r.state().lately == Ids{"b"});  // asked for, not heard
        r.grant();
        r.ticks(2);
        CHECK(r.phase() == Phase::Playing && r.state().lately == (Ids{"a", "b"}) && kept.lately == (Ids{"a", "b"}));
        r.radio.play("b");
        r.ticks(2);
        CHECK(r.state().lately == (Ids{"b", "a"}) && r.phase() == Phase::Playing);
    }
    std::puts("PASS likes and the stations heard last are kept; a like that is not written down is not taken");

    {
        Rig r({"ok", "ok"});
        const auto other = [](int n) { return Station{"rb-" + std::to_string(n), "Other " + std::to_string(n), "ok" + std::to_string(n), ""}; };
        const auto look = [&](int n) { const auto name = "other " + std::to_string(n); CHECK(r.radio.search(name)); r.radio.found(name, std::vector{other(n)}); };
        CHECK(!r.radio.search("the radio") && r.state().search == Search::None);
        CHECK(r.radio.search("other") && r.state().search == Search::Searching && r.radio.results().empty());
        r.radio.found("before", std::vector{other(9)});
        CHECK(r.state().search == Search::Searching);
        r.radio.found("other", std::nullopt);
        CHECK(r.state().search == Search::Offline && r.radio.results().empty() && r.radio.play("rb-1").problem == Problem::NoSuchStation);
        look(1);
        CHECK(r.state().search == Search::Done && r.radio.results().size() == 1 && r.radio.list().size() == 2);
        CHECK(r.radio.like("rb-1", true).reason == Reason::Ok && r.radio.list().size() == 3);
        r.radio.play("a");
        r.grant();
        for (int n = 2; n < 30; ++n) {
            look(n);
            CHECK(r.radio.play("rb-" + std::to_string(n)).reason == Reason::Ok && r.radio.list().size() <= Radio::MostStations);
            r.ticks(2);
            CHECK(r.phase() == Phase::Playing && r.state().lately.size() <= Radio::MostStations);
        }
        const auto has = [&](const char* id) { return find(r.radio.list(), id) != nullptr; };
        CHECK(has("a") && has("b") && has("rb-1") && has("rb-29") && has("rb-28") && !has("rb-2") && r.radio.list().size() == Radio::MostStations);
        for (const auto& id : r.state().lately) CHECK(has(id.c_str()));
    }
    std::puts("PASS a station found is one of the radio's once it is played or liked; the list has a bound, and what is liked stays");
}

// The audio service ends while the radio has its turn (AUD-T24, AUD-T26), and another begins.
void afterTheService() {
    const auto gone = [](Rig& r) {  // playing, and then nobody answers
        r.playing("a");
        r.audio.answers = false;
        r.audio.ops.clear();
        r.radio.audioGone();
        CHECK(r.phase() == Phase::Waiting && r.state().station == "a" && r.state().wanted && r.state().problem == Problem::None && !r.player.on);
        CHECK(r.state().waits == Waits::CarsSound);
    };
    {
        Rig r({"ok", "ok"});
        r.revision = 100;
        gone(r);
        r.ticks(5);
        CHECK(r.audio.ops == "ask|ask|ask|ask|ask" && r.phase() == Phase::Waiting && r.player.plays == 1);
        r.audio.answers = true;
        r.revision = 0;  // it counts anew
        r.ticks(3);
        CHECK(r.audio.ops == "ask|ask|ask|ask|ask|ask" && r.phase() == Phase::Waiting && r.player.plays == 1);  // asked, not given
        CHECK(r.state().waits == Waits::CarsSound);
        r.decide(Lease::Delayed);  // it is back, and a call has the turn
        CHECK(r.state().waits == Waits::OtherSound);
        r.grant();
        r.ticks(1);
        CHECK(r.phase() == Phase::Playing && r.state().station == "a" && r.player.plays == 2 && r.audio.wish == Intent::Playing);
        r.ticks(120);
        CHECK(r.phase() == Phase::Playing && r.player.plays == 2);
    }
    std::puts("PASS AUD-T24 AUD-T26 the audio service goes and comes: the same station plays again, when its turn is given");
    {
        Rig r({"ok"});
        gone(r);
        r.ticks(29);
        CHECK(r.phase() == Phase::Waiting);
        r.ticks(1);
        CHECK(r.stopped(Problem::AudioGone));
        r.audio.answers = true;
        r.ticks(60);
        CHECK(r.stopped(Problem::AudioGone) && r.player.plays == 1);  // never by itself after that

        Rig late({"ok"});  // it is there, and the turn does not come: another has it
        gone(late);
        late.audio.answers = true;
        late.audio.turn = Lease::Delayed;
        late.ticks(30);
        CHECK(late.stopped(Problem::AudioGone) && late.audio.ops == "ask|stopped|release" && late.player.plays == 1);
        late.grant();
        CHECK(late.stopped(Problem::AudioGone) && late.player.plays == 1);
    }
    std::puts("PASS it waits half a minute and no longer");
    {
        Rig call({"ok"});  // a call had paused it: the new service does not know of that
        call.playing("a");
        call.pause();
        call.radio.audioGone();
        CHECK(call.stopped(Problem::AudioGone));
        call.ticks(40);
        CHECK(call.stopped(Problem::AudioGone) && call.audio.ops == "ask|playing");
        Rig before({"ok"});  // nor of one that it was still waiting for
        before.radio.play("a");
        before.decide(Lease::Delayed);
        before.radio.audioGone();
        before.ticks(40);
        CHECK(before.stopped(Problem::AudioGone) && before.audio.ops == "ask");
    }
    std::puts("PASS what the car had paused does not come up again over a call");
    {
        Rig r({"ok", "ok"});
        gone(r);
        r.radio.stop();
        CHECK(r.stopped(Problem::None));
        r.audio.answers = true;
        r.ticks(40);
        CHECK(r.stopped(Problem::None) && r.audio.ops.empty() && r.player.plays == 1);

        Rig other({"ok", "ok"});
        gone(other);
        other.ticks(20);
        CHECK(other.radio.play("b").reason == Reason::Ok && other.phase() == Phase::Waiting && other.state().station == "b");
        other.ticks(20);  // the wish is a new one
        CHECK(other.phase() == Phase::Waiting);
        other.audio.answers = true;
        other.ticks(1);
        other.grant();
        other.ticks(1);
        CHECK(other.phase() == Phase::Playing && other.state().station == "b" && other.player.plays == 2);

        Rig film({"ok"});
        gone(film);
        film.audio.answers = true;
        film.audio.turn = Lease::Denied;
        film.ticks(1);
        CHECK(film.stopped(Problem::OtherSource));
        Rig taken({"ok"});
        gone(taken);
        taken.audio.answers = true;
        taken.ticks(1);
        taken.decide(Lease::Revoked, Notice::Loss);
        CHECK(taken.stopped(Problem::OtherSource));
        taken.ticks(40);
        CHECK(taken.stopped(Problem::OtherSource) && taken.player.plays == 1);
    }
    std::puts("PASS meanwhile the person's stop, another station and another source win");
    {
        Rig r({"ok"});
        gone(r);
        r.audio.answers = true;
        r.ticks(1);
        r.radio.decided({++r.revision, r.audio.lease, Lease::Revoked, Notice::Loss, false, false, true});  // it has no sound yet
        CHECK(r.phase() == Phase::Waiting);
        r.ticks(1);
        r.radio.audioGone();  // and that one goes, too
        CHECK(r.phase() == Phase::Waiting);
        r.ticks(1);
        r.grant();
        r.ticks(1);
        CHECK(r.phase() == Phase::Playing && r.audio.ops == "ask|ask|ask|playing");
        r.radio.decided({++r.revision, r.audio.lease, Lease::Revoked, Notice::Loss, false, false, true});
        CHECK(r.stopped(Problem::AudioGone));  // while it plays, that is an end, and no other source's doing
    }
    std::puts("PASS a service that has no sound yet, or goes a second time, is asked again");
}

// What played is over by itself (AUD-T25: under a session manager that starts anew the player's stream ends).
void afterItsEnd() {
    const auto ends = [](Rig& r) {
        r.player.url = "stops";
        r.ticks(4);
        CHECK(r.phase() == Phase::Starting && r.state().wanted && r.state().problem == Problem::None && !r.player.on);
    };
    {
        Rig r({"ok"});
        r.playing("a");
        ends(r);
        CHECK(r.audio.ops == "ask|playing" && r.player.plays == 1);  // its turn stays
        r.ticks(2);
        CHECK(r.player.plays == 1);
        r.ticks(2);
        CHECK(r.phase() == Phase::Playing && r.state().station == "a" && r.player.plays == 2 && !r.radio.aside(r.radio.list()[0]));
        r.ticks(40);
        r.player.url = "stops";
        r.ticks(4);
        CHECK(r.stopped(Problem::StoppedPlaying, "Station a") && r.player.plays == 2);  // a second time within the minute
        r.playing("a");
        r.ticks(20);
        ends(r);
        r.ticks(4);
        CHECK(r.phase() == Phase::Playing);
    }
    for (const char* then : {"dead", "stops"}) {
        Rig r({then});
        r.radio.play("a");
        r.grant();
        r.player.url = "ok";
        r.ticks(1);
        CHECK(r.phase() == Phase::Playing);
        ends(r);
        r.ticks(4);
        CHECK(r.stopped(Problem::StoppedPlaying, "Station a") && r.player.plays == 2 && r.radio.aside(r.radio.list()[0]));
    }
    std::puts("PASS AUD-T25 a station that ends is begun once more, and no second time within a minute");
    {
        Rig r({"ok", "ok"});
        r.playing("a");
        ends(r);
        r.radio.stop();
        r.ticks(10);
        CHECK(r.stopped(Problem::None) && r.player.plays == 1);
        Rig other({"ok", "ok"});
        other.playing("a");
        ends(other);
        other.radio.play("b");
        other.ticks(10);
        CHECK(other.phase() == Phase::Playing && other.state().station == "b" && other.player.plays == 2);
        Rig call({"ok"});
        call.playing("a");
        ends(call);
        call.pause();
        call.ticks(10);
        CHECK(call.phase() == Phase::Paused && call.player.plays == 1);
        call.resume(true);
        call.ticks(1);
        CHECK(call.phase() == Phase::Playing && call.player.plays == 2);
        Rig both({"ok"});  // PipeWire takes both along: the stream first, then the service
        both.playing("a");
        ends(both);
        both.radio.audioGone();
        both.ticks(1);
        CHECK(both.phase() == Phase::Waiting && both.player.plays == 1);
        both.grant();
        both.ticks(1);
        CHECK(both.phase() == Phase::Playing && both.player.plays == 2);
    }
    {
        Rig r({"ok", "stops", "ok"});  // one that `next` came to gives way to the one after it
        r.playing("a");
        r.radio.next();
        r.player.url = "ok";
        r.ticks(1);
        ends(r);
        r.ticks(6);
        CHECK(r.phase() == Phase::Playing && r.state().station == "c" && r.player.plays == 4);
    }
    std::puts("PASS meanwhile the person, a call and the service's end count as ever");
}

}  // namespace

// After a crash the station is played again (Radio::resume): with no network yet it is tried again soon, quietly, for two
// minutes; then shown stopped. Whatever the person asks ends it.
void afterACrash() {
    const auto quiet = [](const Rig& r) {
        const auto& s = r.state();
        return s.phase == Phase::Stopped && s.problem == Problem::None && s.station == "a" && s.name == "Station a" && !s.wanted;
    };
    // tried, after so many seconds: true when it was asked for again
    const auto again = [](Rig& r, int after) {
        r.ticks(after - 1);
        if (r.phase() != Phase::Stopped) return false;
        r.ticks(1);
        if (r.phase() != Phase::Waiting) return false;
        r.grant();
        r.ticks(1);
        return true;
    };
    {
        Rig r({"ok", "ok"});
        r.player.offline = true;
        CHECK(r.radio.resume("a").reason == Reason::Ok);
        r.grant();
        r.ticks(1);
        CHECK(quiet(r) && r.player.plays == 1 && !r.radio.aside(r.radio.list()[0]));
        CHECK(again(r, 1) && quiet(r) && again(r, 2) && quiet(r) && again(r, 4) && quiet(r) && r.player.plays == 4);
        r.player.offline = false;  // the network comes
        CHECK(again(r, 8) && r.phase() == Phase::Playing && r.state().wanted && r.state().station == "a");
        r.player.offline = true;   // and goes, later: as any station that stops, said
        r.ticks(5);
        CHECK(r.state().problem != Problem::None || r.phase() != Phase::Stopped);
    }
    std::puts("PASS after a crash, a station that cannot play yet is tried again soon, quietly");
    {
        Rig r({"ok"});
        r.player.offline = true;
        r.radio.resume("a");
        r.grant();
        r.ticks(1);
        const Millis began = r.now - 1000;
        while (r.now - began < Radio::ResumeFor + 60'000) {
            r.ticks(1);
            if (r.phase() == Phase::Waiting) r.grant();
        }
        const int plays = r.player.plays;
        CHECK(plays >= 7 && plays <= 9);  // 1, 2, 4, 8, 16, 32, 60 s
        r.ticks(300);
        CHECK(quiet(r) && r.player.plays == plays);
    }
    std::puts("PASS after two minutes it is shown stopped, with no problem");
    {
        Rig r({"ok", "ok"});
        r.player.offline = true;
        r.radio.resume("a");
        r.grant();
        r.ticks(1);
        CHECK(quiet(r) && r.radio.stop().reason == Reason::Ok);
        r.ticks(30);
        CHECK(r.stopped(Problem::None) && r.player.plays == 1);
        r.radio.resume("a");
        r.grant();
        r.ticks(1);
        CHECK(quiet(r) && r.radio.play("b").reason == Reason::Ok);  // the person's own choice: said if it fails
        r.grant();
        r.ticks(1);
        CHECK(r.stopped(Problem::DidNotPlay, "Station b"));
        r.ticks(30);
        CHECK(r.stopped(Problem::DidNotPlay, "Station b") && r.player.plays == 3);
    }
    {
        Rig r({"ok"});
        r.player.offline = true;
        r.radio.resume("a");
        r.grant();
        r.decide(Lease::Revoked, Notice::Loss);  // another sound takes the turn: that is said, and not tried again
        CHECK(r.stopped(Problem::OtherSource));
        r.ticks(30);
        CHECK(r.stopped(Problem::OtherSource) && r.player.plays == 1);
    }
    std::puts("PASS whatever the person asks ends it, and so does another sound");
}

// With no internet a station gives no sound, and it is no fault of the station's (2 January 2027, the SITL guest with
// its way out cut: "No sound from … · choose another", and each one tried was set aside).
// A play by a name that is none of the radio's: looked for in the directory.
struct Seeker : Rig {
    std::vector<std::pair<uint64_t, std::string>> asked;
    explicit Seeker(std::vector<std::string> kinds = {"ok", "ok"}) : Rig(std::move(kinds)) {
        radio.asksDirectory([this](uint64_t n, const std::string& words) { asked.emplace_back(n, words); });
    }
    static Station one(int n) { return {"rb-" + std::to_string(n), "Blue Wave " + std::to_string(n), "wave-" + std::to_string(n), "surf"}; }
    void answer(std::optional<std::vector<Station>> found, size_t which = 0) { radio.sought(asked.at(which ? which - 1 : asked.size() - 1).first, found); }
    bool looks(Phase p, const char* words = "blue wave") const {
        const auto& s = state();
        return s.phase == p && s.station.empty() && s.name == words && s.problem == Problem::None && s.wanted;
    }
    bool on(const char* id, Phase p = Phase::Playing, Problem why = Problem::None, const char* about = "") const {
        const auto& s = state();
        return s.phase == p && s.station == id && s.problem == why && s.about == about;
    }
};

void byName() {
    const std::vector<Station> found = {Seeker::one(1), Seeker::one(2)};
    {
        Seeker r;
        const auto a = r.radio.play("blue wave");
        CHECK(a.reason == Reason::Ok && a.problem == Problem::None && r.looks(Phase::Waiting) && r.asked.size() == 1);
        CHECK(r.asked[0].second == "blue wave" && r.audio.ops == "ask" && r.state().waits == Waits::Turn);
        r.grant();
        CHECK(r.looks(Phase::Starting) && r.audio.wish == Intent::Playing && r.player.plays == 0);
        r.ticks(2);
        CHECK(r.looks(Phase::Starting) && r.player.looks == 0);
        r.answer(found);
        CHECK(r.on("rb-1", Phase::Starting) && r.state().name == "Blue Wave 1" && r.player.plays == 1 && r.radio.list().size() == 3);
        r.ticks(1);
        CHECK(r.on("rb-1") && r.state().lately.front() == "rb-1" && r.state().search == Search::None && r.state().query.empty() &&
              r.radio.results().empty());
    }
    std::puts("PASS a name none of the radio's has is looked for, and the first one found is played");
    {
        Seeker r;
        r.radio.play("blue wave");
        r.answer(found);  // before the turn
        CHECK(r.on("rb-1", Phase::Waiting) && r.player.plays == 0);
        r.grant();
        CHECK(r.on("rb-1", Phase::Starting) && r.player.plays == 1);
    }
    {
        Seeker r;  // one the list has already, by its name: not a second time
        r.playing("a");
        r.radio.play("blue wave");
        r.answer(std::vector<Station>{{"rb-9", "Station b", "wave-9", ""}});
        CHECK(r.on("b", Phase::Starting) && r.radio.list().size() == 2);
    }
    {
        Seeker r;
        CHECK(r.radio.play("the radio").problem == Problem::NoSuchStation && r.radio.play("  ").reason == Reason::Invalid);
        CHECK(r.asked.empty() && r.audio.ops.empty());
        CHECK(r.radio.like("blue wave", true).reason == Reason::NoSuch && r.asked.empty());
    }
    std::puts("PASS no telling word, no search: no such station at once");
    {
        Seeker r;
        r.playing("a");
        const int plays = r.player.plays, stops = r.player.stops;
        r.radio.play("blue wave");
        CHECK(r.looks(Phase::Starting) && r.player.plays == plays && r.player.stops == stops && r.player.on);
        r.ticks(2);
        r.answer(std::vector<Station>{});
        CHECK(r.on("a", Phase::Playing, Problem::NoSuchStation, "blue wave") && r.state().name == "Station a" && r.player.plays == plays && r.player.on);
        r.ticks(5);
        CHECK(r.on("a", Phase::Playing, Problem::NoSuchStation, "blue wave") && r.player.looks > 1);  // looked at as before
        r.radio.play("blue wave");
        r.answer(std::nullopt);
        CHECK(r.on("a", Phase::Playing, Problem::NoInternet, "blue wave") && r.player.plays == plays);
        r.radio.play("blue wave");
        CHECK(r.looks(Phase::Starting));
        r.ticks(8);
        CHECK(r.on("a", Phase::Playing, Problem::NoInternet, "blue wave"));  // not answered within SeekWait
        const auto revision = r.state().revision;
        r.answer(found);
        CHECK(r.state().revision == revision);
    }
    std::puts("PASS nothing found, or no answer: what played goes on, and the problem is said with the words");
    {
        Seeker r;
        r.radio.play("blue wave");
        r.grant();
        r.answer(std::vector<Station>{});
        CHECK(r.stopped(Problem::NoSuchStation, "blue wave") && r.audio.ops.find("release") != std::string::npos);
        r.radio.play("blue wave");
        r.ticks(7);
        CHECK(r.state().phase == Phase::Waiting);
        r.ticks(1);
        CHECK(r.stopped(Problem::NoInternet, "blue wave"));
    }
    std::puts("PASS nothing found while nothing played: stopped");
    {
        const auto late = [&](const char* what, auto&& act, auto&& is) {
            Seeker r;
            r.playing("a");
            r.radio.play("blue wave");
            act(r);
            const auto revision = r.state().revision;
            const int plays = r.player.plays;
            r.answer(found, 1);
            if (r.state().revision != revision || r.player.plays != plays || !is(r)) {
                std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, what);
                std::exit(1);
            }
        };
        late("stop", [](Seeker& r) { r.radio.stop(); }, [](Seeker& r) { return r.stopped(Problem::None); });
        late("next", [](Seeker& r) { r.radio.next(); }, [](Seeker& r) { return r.on("b", Phase::Starting); });
        late("play", [](Seeker& r) { r.radio.play("b"); }, [](Seeker& r) { return r.on("b", Phase::Starting); });
        late("find", [](Seeker& r) { r.radio.search("swiss"); }, [](Seeker& r) { return r.on("a") && r.state().search == Search::Searching; });
        late("another name", [](Seeker& r) { r.radio.play("red wave"); }, [](Seeker& r) { return r.looks(Phase::Starting, "red wave"); });
        late("the turn lost", [](Seeker& r) { r.decide(Lease::Revoked, Notice::Loss); }, [](Seeker& r) { return r.stopped(Problem::OtherSource); });
    }
    {
        Seeker r;  // a second name: what sounded before the first one is what stays
        r.playing("a");
        r.radio.play("blue wave");
        r.radio.play("red wave");
        r.answer(std::vector<Station>{});
        CHECK(r.on("a", Phase::Playing, Problem::NoSuchStation, "red wave"));
    }
    std::puts("PASS stop, next, another play, a search by hand: hers is over, and a late answer changes nothing");
    {
        Seeker r;  // a call comes while it looks
        r.playing("a");
        r.radio.play("blue wave");
        r.pause();
        CHECK(r.looks(Phase::Paused) && !r.player.on);
        r.answer(std::vector<Station>{});
        CHECK(r.on("a", Phase::Paused, Problem::NoSuchStation, "blue wave"));
        r.resume(true);
        CHECK(r.state().phase == Phase::Starting && r.player.on);
        r.radio.play("blue wave");
        r.pause();
        r.resume(true);
        CHECK(r.looks(Phase::Starting) && !r.player.on);
        r.answer(std::vector<Station>{});  // it was stopped meanwhile: begun again
        CHECK(r.on("a", Phase::Starting, Problem::NoSuchStation, "blue wave") && r.player.on);
    }
    {
        Seeker r;
        r.playing("a");
        r.radio.play("blue wave");
        r.radio.audioGone();
        r.ticks(1);
        r.grant();
        r.answer(std::vector<Station>{});
        CHECK(r.on("a", Phase::Starting, Problem::NoSuchStation, "blue wave") && r.player.on);
    }
    {
        Seeker r;  // the call is over before the directory answers
        r.playing("a");
        r.radio.play("blue wave");
        r.pause();
        r.resume(true);
        r.answer(std::vector<Station>{});
        CHECK(r.on("a", Phase::Starting, Problem::NoSuchStation, "blue wave") && r.player.on);
    }
    {
        Seeker r;  // what the player still says of the one that sounds is not taken meanwhile
        r.playing("a");
        r.radio.play("blue wave");
        Reading gone;
        gone.start = 1;
        r.radio.heard(gone);
        CHECK(r.looks(Phase::Starting));
    }
    std::puts("PASS a call, or the car's sound anew, while it looks: the station before is begun again");
    {
        Seeker r;  // the list is full: the one that sounds is not the one that goes
        r.grant();
        std::string id;
        for (int n = 1; n <= 20; ++n) {
            r.radio.play("blue wave " + std::to_string(n));
            if (n == 1) r.grant();
            r.answer(std::vector<Station>{Seeker::one(n)});
            r.ticks(1);
            CHECK(r.on(("rb-" + std::to_string(n)).c_str()) || r.on(("rb-" + std::to_string(n)).c_str(), Phase::Starting));
        }
        CHECK(r.radio.list().size() == Radio::MostStations);
    }
    std::puts("PASS stations found by name stay within the list's bound");
    {
        Seeker r;
        CHECK(r.radio.resume("rb-gone").reason == Reason::NoSuch && r.asked.empty() && r.audio.ops.empty());
    }
    std::puts("PASS after a crash a station that is gone is not looked for");
}

void withoutTheNet() {
    const std::vector<std::string> web = {"http://radio.example/a", "http://radio.example/b", "http://radio.example/c"};
    {
        Rig r(web);
        int asks = 0;
        r.radio.asksNet([&] { ++asks; });
        r.player.offline = true;
        r.radio.play("a");
        r.grant();
        r.ticks(1);
        CHECK(r.stopped(Problem::DidNotPlay, "Station a") && asks == 1);  // its own words, while the net is asked
        r.ticks(3);                                                        // not answered within NetWait
        CHECK(r.stopped(Problem::NoInternet, "Station a") && !r.radio.aside(r.radio.list()[0]));
        r.ticks(29);
        CHECK(asks == 1);
        r.ticks(1);
        CHECK(asks == 2);  // every NetAgain
        r.radio.reached(false);
        CHECK(r.state().problem == Problem::NoInternet);
        r.ticks(30);
        CHECK(asks == 3);
        r.player.offline = false;
        r.radio.reached(true);  // back: the same station again, by itself
        r.grant();
        r.ticks(1);
        CHECK(r.phase() == Phase::Playing && r.state().station == "a" && r.state().problem == Problem::None);
    }
    std::puts("PASS without the net a station's silence is said as no internet, and it plays again by itself when the net is back");
    {
        Rig r(web);
        int asks = 0;
        r.radio.asksNet([&] { ++asks; });
        r.player.offline = true;
        r.radio.play("a");
        r.grant();
        r.ticks(1);
        r.radio.reached(true);  // the directory answers: the station's own trouble
        r.ticks(40);
        CHECK(r.stopped(Problem::DidNotPlay, "Station a") && r.radio.aside(r.radio.list()[0]) && asks == 1);
    }
    {
        Rig r({"dead", "ok"});  // CONTROL: one of the car's own sources, not the internet's: nothing is asked
        int asks = 0;
        r.radio.asksNet([&] { ++asks; });
        r.radio.play("a");
        r.grant();
        r.ticks(5);
        CHECK(r.stopped(Problem::DidNotPlay, "Station a") && asks == 0);
    }
    std::puts("PASS the net answers, or the source is the car's own: the station's own words stay");
    {
        Rig r(web);
        int asks = 0;
        r.radio.asksNet([&] { ++asks; });
        r.playing("a");
        r.player.offline = true;
        r.radio.next();  // b, then the radio goes on by itself to c: none plays without the net
        r.ticks(4);
        CHECK(r.stopped(Problem::NoInternet, "Station b") && asks == 1);
        for (const auto& s : r.radio.list()) CHECK(!r.radio.aside(s));
    }
    std::puts("PASS going on to the next without the net: no internet, and none of them set aside");
    {
        Rig r(web);
        int asks = 0;
        r.radio.asksNet([&] { ++asks; });
        r.player.offline = true;
        r.radio.play("a");
        r.grant();
        r.ticks(4);
        CHECK(r.state().problem == Problem::NoInternet);
        r.radio.stop();  // the person: the wait is over
        r.ticks(120);
        r.radio.reached(true);
        CHECK(asks == 1 && r.stopped(Problem::None) && r.player.plays == 1);
    }
    std::puts("PASS whatever the person asks ends the wait for the net");
}

int main() {
    ivx::net::retryJitter = [] { return 1.0; };
    byName();
    withoutTheNet();
    afterACrash();
    theModule();
    itsFaults();
    more();
    afterTheService();
    afterItsEnd();
}
