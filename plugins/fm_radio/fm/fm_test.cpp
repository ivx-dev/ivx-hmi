// The FM radio (Fm.h) with its stand-in tuner, on a test clock. Of IVX-INF 4.2: "Check bounds and step alignment at the
// owner. Save only a confirmed station against its band plan and profile. A plan change invalidates incompatible
// presets. Clear earlier station metadata when retuning. Reception quality, stereo lock and RDS text have independent
// validity." and "During a retune gate old audio and metadata. Reuse an existing valid playback lease or acquire a new one
// before unmuting ... Never report audible playback from a tune result alone."
#include "Fm.h"
#include "StandIn.h"

#include <cstdio>
#include <cstdlib>
#include <memory>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

using namespace ivx::fm;

namespace {

constexpr Hz MHz(double m) { return static_cast<Hz>(m * 1000 + 0.5) * 1000; }

struct FakeAudio : Audio {
    Lease give = Lease::Active;
    bool answers = true, knows = true;
    int requests = 0, releases = 0;
    uint64_t lease = 0;
    Asked request() override {
        ++requests;
        if (!answers) return {};
        return {true, ++lease, give};
    }
    bool renew(uint64_t) override { return knows; }
    void release(uint64_t) override { ++releases; }
    void intent(Intent) override {}
};

struct Rig {
    Millis t = 1000;
    FakeAudio audio;
    std::unique_ptr<StandIn> tuner;
    std::unique_ptr<Fm> fm;
    Stored kept;
    bool keeps = true;
    int told = 0;
    Rig() {
        Band band = europe();
        band.stereo = band.rds = true;  // the stand-in has both
        tuner = std::make_unique<StandIn>(band, [this] { return t; }, [this](const Reading& r) { fm->heard(r); });
        fm = std::make_unique<Fm>(band, *tuner, audio, [this] { return t; },
                                  [this](const Stored& s) { if (keeps) kept = s; return keeps; }, [this](const State&) { ++told; });
        pass(StandIn::Settle);
    }
    void pass(Millis ms) {  // as the node's timer does it
        for (const Millis end = t + ms; t < end;) {
            t = std::min(end, t + 10);
            tuner->step();
            fm->tick();
        }
    }
    const State& s() const { return fm->state(); }
    Answer tuned(double mhz) {
        const Answer a = fm->tune(MHz(mhz));
        pass(StandIn::Settle + 10);
        return a;
    }
};

}  // namespace

int main() {
    {   // INF-T02: "Send one tune twice, then reuse the ID with different arguments and submit a stale revision | One
        // dispatch, duplicate returns the recorded status, conflicting and stale requests cause zero further calls."
        Rig r;
        CHECK(r.s().phase == Phase::NoStation && r.tuner->dispatched() == 0);  // the snapshot, before any input
        const uint64_t seen = r.s().tuning;
        const Answer first = r.fm->tune(MHz(91.3), "dial-1", seen);
        CHECK(first.reason == Reason::Pending && r.tuner->dispatched() == 1);
        const Answer again = r.fm->tune(MHz(91.3), "dial-1", seen);
        CHECK(again.reason == first.reason && again.tuning == first.tuning && r.tuner->dispatched() == 1);
        r.pass(StandIn::Settle + 10);
        CHECK(r.fm->tune(MHz(91.3), "dial-1", seen).tuning == first.tuning && r.tuner->dispatched() == 1);  // recorded
        CHECK(r.fm->tune(MHz(95.0), "dial-1", seen).reason == Reason::Conflict && r.tuner->dispatched() == 1);
        CHECK(r.fm->tune(MHz(95.0), "dial-2", seen).reason == Reason::Stale && r.tuner->dispatched() == 1);
        CHECK(r.fm->seek(1, "dial-3", seen).reason == Reason::Stale && r.tuner->dispatched() == 1);
        CHECK(r.s().confirmed == MHz(91.3) && r.s().phase == Phase::Tuned);
        CHECK(r.fm->tune(MHz(95.0), "dial-4", r.s().tuning).reason == Reason::Pending && r.tuner->dispatched() == 2);
        std::puts("PASS INF-T02 one dispatch for a tune sent twice; the same id with other arguments, and a stale revision: no call");
    }
    {   // INF-T04: "Reject a retune, then unplug during a second tune and reconnect | No premature success. Pending
        // display clears, old metadata disappears, new session takes a snapshot before input."
        Rig r;
        r.tuned(88.6);
        CHECK(r.s().phase == Phase::Tuned && r.s().rds.valid && r.s().rds.value == "FJORD FM" && r.s().stereo.valid);
        r.fm->tune(MHz(99.9));  // too weak to be a station
        CHECK(r.s().phase == Phase::Tuning && r.s().pending == MHz(99.9) && r.s().confirmed == 0);
        CHECK(!r.s().rds.valid && !r.s().level.valid && !r.s().stereo.valid && r.tuner->muted());  // gated at once
        r.pass(StandIn::Settle + 10);
        CHECK(r.s().phase == Phase::NoStation && r.s().pending == 0 && r.s().confirmed == 0 && r.s().problem == Problem::NoStation);
        r.fm->tune(MHz(91.3));
        r.pass(StandIn::Settle / 2);
        CHECK(r.s().phase == Phase::Tuning && r.s().confirmed == 0);  // not before the tuner says it
        r.tuner->unplug();
        CHECK(r.s().phase == Phase::Unavailable && r.s().pending == 0 && r.s().problem == Problem::TunerGone);
        r.pass(StandIn::Settle * 2);
        CHECK(r.s().confirmed == 0 && r.s().phase == Phase::Unavailable);  // the tune it lost says nothing
        const int before = r.tuner->dispatched();
        CHECK(r.fm->tune(MHz(95.0)).reason == Reason::Unavailable && r.tuner->dispatched() == before);
        r.tuner->plug();
        CHECK(r.s().phase == Phase::Starting);
        CHECK(r.fm->tune(MHz(95.0)).reason == Reason::Busy && r.fm->seek(1).reason == Reason::Busy && r.tuner->dispatched() == before);
        r.pass(StandIn::Settle + 10);
        CHECK(r.s().phase == Phase::Tuned && r.s().confirmed == MHz(91.3));  // where it was left, as it says itself
        CHECK(r.fm->tune(MHz(95.0)).reason == Reason::Pending && r.tuner->dispatched() == before + 1);
        std::puts("PASS INF-T04 a retune rejected, a tune lost to an unplugged tuner: nothing tuned before it is said, nothing old stays, and a snapshot before input");
    }
    {   // INF-T03: "Acknowledge, expire, then deliver late matching evidence and a prior-session event | Old loss and
        // unrelated timers change nothing"
        Rig r;
        r.tuned(91.3);
        r.fm->play();
        r.pass(StandIn::Every + 20);
        CHECK(r.s().audible && r.s().level.valid);
        const uint64_t was = r.s().tuning;
        // The stream of readings stops: what was heard expires, and it is not reception any more.
        r.tuner->unplug();
        r.tuner->plug();
        r.pass(StandIn::Settle + 10);
        CHECK(r.s().phase == Phase::Tuned && r.s().tuning > was && !r.s().audible);
        const uint64_t revision = r.s().revision, tuning = r.s().tuning;
        Reading late;  // the answer to a tune of the session before
        late.what = Reading::Locked;
        late.session = 1;
        late.hz = MHz(88.6);
        late.level = 90;
        late.rds = "FJORD FM";
        r.fm->heard(late);
        Reading loss;  // a loss of the tuner before it came back
        loss.what = Reading::Lost;
        loss.session = 2;
        r.fm->heard(loss);
        Decision old;  // of a lease that is not this one
        old.lease = 999;
        old.revision = 100;
        old.state = Lease::Revoked;
        r.fm->decided(old);
        Reading signal;  // what it heard at this very station, in the session before
        signal.what = Reading::Signal;
        signal.session = 1;
        signal.hz = MHz(91.3);
        signal.level = 99;
        signal.rds = "OTHER";
        r.fm->heard(signal);
        CHECK(r.s().revision == revision && r.s().tuning == tuning && r.s().confirmed == MHz(91.3) && r.s().phase == Phase::Tuned);
        // Matching and late: the answer to a tune of 88.6 comes while 88.6 is asked again, after another.
        r.fm->tune(MHz(88.6));
        r.t += 40;
        r.fm->tune(MHz(95.0));
        r.t += 40;
        r.fm->tune(MHz(88.6));
        r.pass(StandIn::Settle - 60);  // the first's answer is due, the last's is not
        CHECK(r.s().phase == Phase::Tuning && r.s().confirmed == 0 && r.s().pending == MHz(88.6));
        r.pass(80);
        CHECK(r.s().phase == Phase::Tuned && r.s().confirmed == MHz(88.6));
        // Its readings stop: in Expire they are gone, and timers after that change nothing more.
        Rig quiet;
        quiet.tuned(95.0);
        CHECK(quiet.s().level.valid && quiet.s().rds.value == "VALLEY");
        for (int i = 0; i < 400; ++i) { quiet.t += 10; quiet.fm->tick(); }  // the tuner says nothing
        CHECK(!quiet.s().level.valid && !quiet.s().rds.valid && !quiet.s().audible && quiet.s().confirmed == MHz(95.0));
        const uint64_t after = quiet.s().revision;
        for (int i = 0; i < 400; ++i) { quiet.t += 10; quiet.fm->tick(); }
        CHECK(quiet.s().revision == after);
        std::puts("PASS INF-T03 late evidence of a session before, a loss of the tuner before and another lease's decision change nothing; what is not heard again expires once");
    }
    {   // INF-T07, its stand-in half: "Test band endpoints, off-grid frequency, silence, weak signal and stream loss on
        // each FM candidate | Zero invalid tunes. No stale station text or false reception." The receiver's half, its RF
        // setup, sample drops, CPU, first audio and recovery time: NOT RUN, there is no receiver (RtlSdr.h).
        Rig r;
        const Band& b = r.fm->band();
        CHECK(b.plan == "eu-fm" && b.least == 87500000 && b.most == 108000000 && b.step == 100000 && b.deemphasis_us == 50);
        for (const Hz off : {Hz(87400000), Hz(108100000), Hz(95050000), Hz(0), Hz(4000000000u)})
            CHECK(r.fm->tune(off).reason == Reason::Invalid);
        CHECK(r.tuner->dispatched() == 0);
        r.tuned(87.5);
        CHECK(r.s().phase == Phase::NoStation && r.tuner->dispatched() == 1);
        r.tuned(108.0);
        CHECK(r.s().phase == Phase::Tuned && r.s().rds.value == "EDGE FM" && r.s().stereo.valid && !r.s().stereo.value);
        r.fm->seek(1);  // round the top of the band
        r.pass(2000);
        CHECK(r.s().phase == Phase::Tuned && r.s().confirmed == MHz(88.6));
        r.fm->play();
        r.tuned(101.1);  // a carrier and silence
        r.pass(StandIn::Every * 2);
        CHECK(r.s().phase == Phase::Tuned && r.s().level.valid && !r.s().audible && !r.tuner->muted());
        r.tuned(99.9);  // weak
        CHECK(r.s().phase == Phase::NoStation && !r.s().rds.valid && !r.s().audible);
        r.tuned(91.3);
        r.pass(StandIn::Every + 20);
        CHECK(r.s().audible && r.s().rds.value == "HARBOUR");
        r.tuner->fade(MHz(91.3), 10);  // it grows weak where it plays
        r.pass(StandIn::Every + 20);
        CHECK(!r.s().audible && !r.s().rds.valid && !r.s().stereo.valid && r.s().level.valid && r.s().level.value == 10);
        r.tuner->fade(MHz(91.3), 66);
        r.pass(StandIn::Every + 20);
        CHECK(r.s().audible && r.s().rds.value == "HARBOUR");
        r.tuner->unplug();  // and lost
        CHECK(!r.s().audible && !r.s().rds.valid && r.s().confirmed == 0 && r.s().phase == Phase::Unavailable);
        std::puts("PASS INF-T07 (stand-in) endpoints and the band's wrap; off the grid or the band: no tune; silence, a weak station and a lost tuner: no station text, no reception");
    }
    {   // HMI-T10: "Domain denies command | No false success; confirmed state retained"
        Rig r;
        r.fm->profile("anna", {});
        CHECK(r.fm->savePreset(0).reason == Reason::Refused);  // nothing confirmed
        r.tuned(91.3);
        r.fm->play();
        r.pass(StandIn::Every + 20);
        CHECK(r.s().audible);
        r.keeps = false;
        CHECK(r.fm->savePreset(0).reason == Reason::NotKept && r.s().presets[0] == 0);
        CHECK(r.fm->tune(MHz(91.35)).reason == Reason::Invalid && r.fm->recallPreset(0).reason == Reason::Refused &&
              r.fm->savePreset(Presets).reason == Reason::Invalid && r.fm->cancelSeek().reason == Reason::Refused);
        CHECK(r.s().confirmed == MHz(91.3) && r.s().phase == Phase::Tuned && r.s().audible && r.s().rds.value == "HARBOUR");
        r.keeps = true;
        CHECK(r.fm->savePreset(0).reason == Reason::Done && r.s().presets[0] == MHz(91.3) && r.kept.hz[0] == MHz(91.3));
        std::puts("PASS HMI-T10 what is refused is not done, and the station tuned, heard and named stays");
    }
    {   // Presets, a profile's: "A plan change invalidates incompatible presets."
        Rig r;
        r.fm->profile("anna", {});
        r.tuned(95.0);
        CHECK(r.fm->savePreset(2).reason == Reason::Done);
        const Stored anna = r.kept;
        const uint64_t seen = r.s().tuning;
        r.fm->profile("ben", Stored{"us-fm", {MHz(88.1), 0, 0, 0, 0, 0}});
        CHECK(r.s().presets[0] == 0 && r.s().presets[2] == 0);
        CHECK(r.fm->recallPreset(2, "", seen).reason == Reason::Stale);  // made for anna
        r.fm->profile("anna", anna);
        CHECK(r.s().presets[2] == MHz(95.0));
        r.tuned(88.6);
        CHECK(r.fm->recallPreset(2).reason == Reason::Pending);
        r.pass(StandIn::Settle + 10);
        CHECK(r.s().confirmed == MHz(95.0));
        std::puts("PASS FM-01 presets are a profile's and its band plan's; another's request is stale");
    }
    {   // The turn of sound, asked of the audio service as the web radio asks it.
        Rig r;
        r.tuned(88.6);
        r.audio.give = Lease::Pending;
        CHECK(r.fm->play().reason == Reason::Pending && r.tuner->muted());
        Decision d;
        d.lease = r.audio.lease;
        d.revision = 1;
        d.state = Lease::Active;
        d.notice = Notice::Granted;
        r.fm->decided(d);
        CHECK(!r.tuner->muted() && !r.s().audible);  // the gate is open; heard only with sound
        r.pass(StandIn::Every + 20);
        CHECK(r.s().audible);
        d.revision = 2;
        d.notice = Notice::LossCanDuck;
        r.fm->decided(d);  // a duck: the service sees to it
        CHECK(r.s().audible && !r.tuner->muted());
        d.revision = 3;
        d.state = Lease::Suspended;
        d.notice = Notice::LossTransient;
        r.fm->decided(d);
        CHECK(!r.s().audible && r.tuner->muted() && r.s().wanted);
        d.revision = 4;
        d.state = Lease::Active;
        d.notice = Notice::Restored;
        d.resume = true;
        r.fm->decided(d);
        r.pass(StandIn::Every + 20);
        CHECK(r.s().audible && r.audio.requests == 1);
        r.fm->tune(MHz(91.3));  // a retune keeps the lease, and the gate is shut until it is there
        CHECK(r.tuner->muted() && !r.s().audible);
        r.pass(StandIn::Settle + 10);
        CHECK(!r.tuner->muted() && !r.s().audible && r.audio.requests == 1);
        r.pass(StandIn::Every);
        CHECK(r.s().audible);
        d.revision = 5;
        d.state = Lease::Revoked;
        d.notice = Notice::Loss;
        r.fm->decided(d);
        CHECK(!r.s().audible && !r.s().wanted && r.s().problem == Problem::OtherSource && r.tuner->muted());
        r.audio.give = Lease::Active;
        r.fm->play();
        r.pass(StandIn::Every + 20);
        CHECK(r.s().audible && r.audio.requests == 2);
        r.audio.knows = false;  // the service forgot it
        r.pass(Fm::Renew);
        CHECK(!r.s().audible && r.s().problem == Problem::TurnRanOut && r.tuner->muted());
        r.audio.knows = true;
        r.fm->play();
        r.fm->audioGone();
        CHECK(!r.s().audible && r.s().problem == Problem::AudioGone);
        r.audio.answers = false;
        CHECK(r.fm->play().reason == Reason::Refused && r.s().problem == Problem::AudioNoAnswer && r.tuner->muted());
        // "Stop.", said to Nina: the service ends the turn for the person. As stop(): no other source is named.
        r.audio.answers = true;
        const auto lost = [&](bool failed, bool person) {
            r.fm->play();
            CHECK(r.s().wanted && r.s().problem == Problem::None);
            r.fm->decided({++d.revision, r.audio.lease, Lease::Revoked, Notice::Loss, false, false, failed, person});
            CHECK(!r.s().audible && !r.s().wanted && r.tuner->muted());
            return r.s().problem;
        };
        CHECK(lost(false, true) == Problem::None);
        CHECK(lost(true, false) == Problem::AudioGone);
        CHECK(lost(false, false) == Problem::OtherSource);
        std::puts("PASS FM-02 sound only in its turn and once heard: granted, ducked, suspended, restored, retuned, revoked, forgotten");
    }
    return 0;
}
