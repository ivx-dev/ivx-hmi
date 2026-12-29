#include "Fm.h"

#include <algorithm>

namespace ivx::fm {

Band europe() { return {"eu-fm", 87500000, 108000000, 100000, 50, false, false}; }

Fm::Fm(Band band, Tuner& tuner, Audio& audio, Clock clock, std::function<bool(const Stored&)> keep,
       std::function<void(const State&)> told)
    : band_(std::move(band)), tuner_(tuner), audio_(audio), clock_(std::move(clock)), keep_(std::move(keep)), told_(std::move(told)) {
    tuner_.mute(true);
    // Before any input: where the tuner is, and what it hears there.
    if (tuner_.snapshot(++session_) == Tuner::Unavailable) {
        state_.phase = Phase::Unavailable;
        state_.problem = Problem::TunerUnavailable;
    }
}

// ---- requests ----------------------------------------------------------------------

Answer Fm::once(const std::string& id, const std::string& args, uint64_t expected, const std::function<Answer()>& act) {
    if (!id.empty()) {
        const auto was = std::find_if(done_.begin(), done_.end(), [&](const auto& d) { return d.first == id; });
        if (was != done_.end()) return was->second.first == args ? was->second.second : now(Reason::Conflict);
    }
    const Answer a = expected && expected != state_.tuning ? now(Reason::Stale) : act();
    if (!id.empty()) {
        done_.push_back({id, {args, a}});
        if (done_.size() > Remembered) done_.pop_front();
    }
    return a;
}

Answer Fm::tune(Hz hz, const std::string& id, uint64_t expected) {
    return once(id, "tune " + std::to_string(hz), expected, [&] {
        if (state_.phase == Phase::Starting) return now(Reason::Busy);
        if (state_.phase == Phase::Unavailable) return now(Reason::Unavailable);
        if (!band_.holds(hz)) return now(Reason::Invalid);  // the tuner never hears of it
        return dispatch(hz);
    });
}

Answer Fm::dispatch(Hz hz) {
    ++session_;
    leave();
    state_.pending = hz;
    state_.phase = Phase::Tuning;
    state_.problem = Problem::None;
    ++state_.tuning;
    if (tuner_.tune(hz, session_) == Tuner::Unavailable) {
        state_.pending = 0;
        state_.phase = Phase::Unavailable;
        state_.problem = Problem::TunerUnavailable;
        changed();
        return now(Reason::Unavailable);
    }
    changed();
    return now(Reason::Pending);
}

Answer Fm::seek(int direction, const std::string& id, uint64_t expected) {
    return once(id, "seek " + std::to_string(direction), expected, [&] {
        if (direction != 1 && direction != -1) return now(Reason::Invalid);
        if (state_.phase == Phase::Starting) return now(Reason::Busy);
        if (state_.phase == Phase::Unavailable) return now(Reason::Unavailable);
        const Hz from = state_.confirmed ? state_.confirmed : state_.pending ? state_.pending : band_.least;
        ++session_;
        leave();
        state_.pending = 0;
        state_.phase = Phase::Seeking;
        state_.problem = Problem::None;
        ++state_.tuning;
        if (tuner_.seek(from, direction, session_) == Tuner::Unavailable) {
            state_.phase = Phase::Unavailable;
            state_.problem = Problem::TunerUnavailable;
            changed();
            return now(Reason::Unavailable);
        }
        changed();
        return now(Reason::Pending);
    });
}

Answer Fm::cancelSeek() {
    if (state_.phase != Phase::Seeking) return now(Reason::Refused);
    tuner_.cancel(++session_);  // it says where it stopped, in this session
    state_.phase = Phase::Tuning;
    ++state_.tuning;
    changed();
    return now(Reason::Pending);
}

Answer Fm::savePreset(int slot, const std::string& id, uint64_t expected) {
    return once(id, "save " + std::to_string(slot), expected, [&] {
        if (slot < 0 || slot >= Presets) return now(Reason::Invalid);
        // "Save only a confirmed station against its band plan and profile."
        if (state_.phase != Phase::Tuned || !state_.confirmed || state_.profile.empty()) return now(Reason::Refused);
        Stored next{band_.plan, state_.presets};
        next.hz[slot] = state_.confirmed;
        if (!keep_(next)) return now(Reason::NotKept);  // as before
        state_.presets = next.hz;
        changed();
        return now(Reason::Done);
    });
}

Answer Fm::recallPreset(int slot, const std::string& id, uint64_t expected) {
    return once(id, "recall " + std::to_string(slot), expected, [&] {
        if (slot < 0 || slot >= Presets) return now(Reason::Invalid);
        const Hz hz = state_.presets[slot];
        if (!hz) return now(Reason::Refused);
        if (state_.phase == Phase::Starting) return now(Reason::Busy);
        if (state_.phase == Phase::Unavailable) return now(Reason::Unavailable);
        if (!band_.holds(hz)) return now(Reason::Invalid);
        return dispatch(hz);
    });
}

void Fm::profile(const std::string& name, const Stored& presets) {
    state_.profile = name;
    state_.presets = {};
    if (presets.plan == band_.plan)  // "A plan change invalidates incompatible presets."
        for (int i = 0; i < Presets; ++i)
            if (band_.holds(presets.hz[i])) state_.presets[i] = presets.hz[i];
    ++state_.tuning;  // whatever was asked before is the other person's
    done_.clear();
    changed();
}

// ---- the sound ---------------------------------------------------------------------

Answer Fm::play() {
    state_.wanted = true;
    if (state_.problem == Problem::OtherSource || state_.problem == Problem::AudioNoAnswer || state_.problem == Problem::AudioGone ||
        state_.problem == Problem::TurnRanOut)
        state_.problem = Problem::None;
    if (turn_ == Turn::Mine) {
        open();
        changed();
        return now(Reason::Done);
    }
    if (turn_ != Turn::None) {
        changed();
        return now(Reason::Pending);
    }
    const Asked a = audio_.request();
    if (!a.answered) {
        state_.wanted = false;
        state_.problem = Problem::AudioNoAnswer;
        changed();
        return now(Reason::Refused);
    }
    lease_ = a.lease;
    renewedAt_ = clock_();
    switch (a.state) {
    case Lease::Active:
        turn_ = Turn::Mine;
        audio_.intent(Intent::Playing);
        open();
        changed();
        return now(Reason::Done);
    case Lease::Pending:
    case Lease::Delayed:
        turn_ = Turn::Asked;
        changed();
        return now(Reason::Pending);
    case Lease::Suspended:
        turn_ = Turn::Suspended;
        changed();
        return now(Reason::Pending);
    case Lease::Revoked:
    case Lease::Denied:
        break;
    }
    lease_ = 0;
    state_.wanted = false;
    state_.problem = Problem::OtherSource;
    changed();
    return now(Reason::Refused);
}

Answer Fm::stop() {
    endTurn(Problem::None);
    changed();
    return now(Reason::Done);
}

void Fm::open() {  // "Reuse an existing valid playback lease or acquire a new one before unmuting"
    if (turn_ != Turn::Mine || state_.phase != Phase::Tuned || gate_) return;
    gate_ = true;
    tuner_.mute(false);
}

void Fm::shut() {
    gate_ = false;
    sound_ = false;
    state_.audible = false;
    tuner_.mute(true);
}

void Fm::endTurn(Problem why) {
    if (turn_ != Turn::None) {
        audio_.intent(Intent::Stopped);
        audio_.release(lease_);
    }
    turn_ = Turn::None;
    lease_ = 0;
    shut();
    state_.wanted = false;
    if (why != Problem::None) state_.problem = why;
}

void Fm::decided(const Decision& d) {
    if (turn_ == Turn::None || d.lease != lease_ || d.revision < decisionRevision_) return;
    decisionRevision_ = d.revision;
    switch (d.state) {
    case Lease::Active:
        if (turn_ == Turn::Asked) {
            turn_ = Turn::Mine;
            audio_.intent(Intent::Playing);
            open();
            changed();
        } else if (turn_ == Turn::Suspended && d.notice == Notice::Restored) {
            if (d.resume) {
                turn_ = Turn::Mine;
                open();
            } else {
                endTurn(Problem::None);
            }
            changed();
        }
        return;  // else a duck, or its end: the service sees to the volume
    case Lease::Suspended:
        if (turn_ != Turn::Mine) return;
        turn_ = Turn::Suspended;
        shut();
        changed();
        return;
    case Lease::Denied:
    case Lease::Revoked:
        turn_ = Turn::None;  // gone already: nothing to give back
        lease_ = 0;
        shut();
        state_.wanted = false;
        // Another source is named only when one took the turn. The person's stop is no problem, as in stop().
        if (!d.person) state_.problem = d.expired ? Problem::TurnRanOut : d.failed ? Problem::AudioGone : Problem::OtherSource;
        changed();
        return;
    case Lease::Pending:
    case Lease::Delayed:
        return;
    }
}

void Fm::audioGone() {
    if (turn_ == Turn::None) return;
    turn_ = Turn::None;
    lease_ = 0;
    shut();
    state_.wanted = false;
    state_.problem = Problem::AudioGone;
    changed();
}

// ---- the tuner ---------------------------------------------------------------------

void Fm::leave() {
    shut();
    state_.confirmed = 0;
    forget();
}

void Fm::forget() {
    state_.level = {};
    state_.stereo = {};
    state_.rds = {};
}

bool Fm::take(const Reading& r) {  // what it heard: each value only with its own evidence
    Known<int> level;
    Known<bool> stereo;
    Known<std::string> rds;
    if (r.level >= 0) level = {true, std::min(r.level, 100)};
    if (band_.stereo && r.stereo >= 0) stereo = {true, r.stereo == 1};
    if (band_.rds && !r.rds.empty()) rds = {true, r.rds};
    const bool differs = level.valid != state_.level.valid || level.value != state_.level.value || stereo.valid != state_.stereo.valid ||
                         stereo.value != state_.stereo.value || rds.valid != state_.rds.valid || rds.value != state_.rds.value;
    state_.level = level;
    state_.stereo = stereo;
    state_.rds = rds;
    heardAt_ = clock_();
    return differs;
}

void Fm::locked(const Reading& r) {
    state_.confirmed = r.hz;
    state_.pending = 0;
    state_.phase = Phase::Tuned;
    state_.problem = Problem::None;
    take(r);
    sound_ = false;  // "Never report audible playback from a tune result alone."
    state_.audible = false;
    ++state_.tuning;
    if (state_.wanted) open();
    changed();
}

void Fm::heard(const Reading& r) {
    if (r.what == Reading::Back) {
        if (state_.phase != Phase::Unavailable) return;
        state_.phase = Phase::Starting;
        state_.problem = Problem::None;
        ++state_.tuning;
        if (tuner_.snapshot(++session_) == Tuner::Unavailable) {
            state_.phase = Phase::Unavailable;
            state_.problem = Problem::TunerUnavailable;
        }
        changed();
        return;
    }
    if (r.what == Reading::Lost) {
        if (r.session != session_) return;  // a loss of a tuner before this one
        ++session_;  // all it was asked is gone
        endTurn(Problem::None);
        leave();
        state_.pending = 0;
        state_.phase = Phase::Unavailable;
        state_.problem = Problem::TunerGone;
        ++state_.tuning;
        changed();
        return;
    }
    if (r.session != session_) return;  // late: of a tune, a seek or a tuner before this one
    switch (r.what) {
    case Reading::Locked:
        if (!band_.holds(r.hz)) return;
        if (state_.phase == Phase::Tuning && state_.pending && r.hz != state_.pending) return;
        if (state_.phase == Phase::Tuning || state_.phase == Phase::Seeking || state_.phase == Phase::Starting) locked(r);
        return;
    case Reading::NoStation:
        if (state_.phase != Phase::Tuning && state_.phase != Phase::Starting) return;
        state_.problem = state_.phase == Phase::Tuning && state_.pending ? Problem::NoStation : Problem::None;
        state_.pending = 0;
        leave();
        state_.phase = Phase::NoStation;
        ++state_.tuning;
        changed();
        return;
    case Reading::NothingFound:
        if (state_.phase != Phase::Seeking) return;
        state_.phase = Phase::NoStation;
        state_.problem = Problem::NothingFound;
        ++state_.tuning;
        changed();
        return;
    case Reading::Signal: {
        if (state_.phase != Phase::Tuned || r.hz != state_.confirmed) return;
        bool differs = take(r);
        sound_ = r.sound;
        const bool audible = gate_ && turn_ == Turn::Mine && sound_;
        differs |= audible != state_.audible;
        state_.audible = audible;
        if (differs) changed();
        return;
    }
    case Reading::Lost:
    case Reading::Back:
        return;
    }
}

void Fm::tick() {
    const Millis t = clock_();
    if (state_.phase == Phase::Tuned && t - heardAt_ > Expire &&
        (state_.level.valid || state_.stereo.valid || state_.rds.valid || state_.audible)) {
        forget();  // no stale station text, and no reception that is not heard
        sound_ = false;
        state_.audible = false;
        changed();
    }
    if ((turn_ == Turn::Mine || turn_ == Turn::Suspended || turn_ == Turn::Asked) && t - renewedAt_ >= Renew) {
        renewedAt_ = t;
        if (!audio_.renew(lease_)) {
            turn_ = Turn::None;
            lease_ = 0;
            shut();
            state_.wanted = false;
            state_.problem = Problem::TurnRanOut;
            changed();
        }
    }
}

void Fm::changed() {
    ++state_.revision;
    if (told_) told_(state_);
}

const char* name(Phase p) {
    switch (p) {
    case Phase::Starting: return "starting";
    case Phase::Tuning: return "tuning";
    case Phase::Seeking: return "seeking";
    case Phase::Tuned: return "tuned";
    case Phase::NoStation: return "no-station";
    case Phase::Unavailable: return "unavailable";
    }
    return "?";
}

const char* name(Problem p) {
    switch (p) {
    case Problem::None: return "none";
    case Problem::NoStation: return "no-station";
    case Problem::NothingFound: return "nothing-found";
    case Problem::TunerGone: return "tuner-gone";
    case Problem::TunerUnavailable: return "tuner-unavailable";
    case Problem::OtherSource: return "other-source";
    case Problem::AudioNoAnswer: return "audio-no-answer";
    case Problem::AudioGone: return "audio-gone";
    case Problem::TurnRanOut: return "turn-ran-out";
    }
    return "?";
}

const char* name(Reason r) {
    switch (r) {
    case Reason::Pending: return "pending";
    case Reason::Done: return "done";
    case Reason::Invalid: return "invalid";
    case Reason::Stale: return "stale";
    case Reason::Conflict: return "conflict";
    case Reason::Refused: return "refused";
    case Reason::Busy: return "busy";
    case Reason::Unavailable: return "unavailable";
    case Reason::NotKept: return "not-kept";
    }
    return "?";
}

}  // namespace ivx::fm
