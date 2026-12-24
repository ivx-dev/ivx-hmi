#include "StandIn.h"

#include <utility>

namespace ivx::fm {

std::vector<Station> stations() {
    return {
        {88600000, "FJORD FM", 82, true, true},
        {91300000, "HARBOUR", 66, true, true},
        {95000000, "VALLEY", 58, false, true},     // mono
        {99900000, "FAINT", 18, true, true},       // too weak to be one
        {101100000, "QUIET", 61, true, false},     // a carrier, and silence
        {104200000, "", 74, true, true},           // no name sent
        {108000000, "EDGE FM", 57, false, true},   // at the top of the band
    };
}

StandIn::StandIn(Band band, Clock clock, std::function<void(const Reading&)> say, std::vector<Station> list)
    : band_(std::move(band)), clock_(std::move(clock)), say_(std::move(say)), list_(std::move(list)), at_(band_.least) {}

const Station* StandIn::station(Hz hz) const {
    for (const auto& s : list_)
        if (s.hz == hz) return &s;
    return nullptr;
}

Reading StandIn::there(Hz hz, uint64_t session) const {
    Reading r;
    r.session = session;
    r.hz = hz;
    const Station* s = station(hz);
    r.level = s ? s->level : 3;
    if (!s || s->level < Weakest) {
        r.what = Reading::NoStation;
        return r;
    }
    r.what = Reading::Locked;
    r.stereo = s->stereo ? 1 : 0;
    r.rds = s->rds;
    r.sound = s->sound;
    return r;
}

Tuner::Taken StandIn::tune(Hz hz, uint64_t session) {
    if (!plugged_) return Unavailable;
    ++dispatched_;
    seeking_ = false;
    session_ = session;
    at_ = hz;
    due_.push_back({clock_() + Settle, there(hz, session)});
    return Sent;
}

Tuner::Taken StandIn::seek(Hz from, int direction, uint64_t session) {
    if (!plugged_) return Unavailable;
    ++dispatched_;
    session_ = session;
    seeking_ = true;
    seekFrom_ = from;
    seekDirection_ = direction;
    seekSince_ = clock_();
    const Hz span = band_.most - band_.least + band_.step;
    const int steps = static_cast<int>(span / band_.step);
    for (int k = 1; k <= steps; ++k) {  // round the band once
        const int64_t off = (static_cast<int64_t>(from) - band_.least + direction * int64_t(k) * band_.step) % span;
        const Hz hz = static_cast<Hz>(band_.least + (off < 0 ? off + span : off));
        const Reading r = there(hz, session);
        if (r.what == Reading::Locked) {
            due_.push_back({seekSince_ + Settle + k * PerStep, r});
            return Sent;
        }
    }
    Reading none;
    none.what = Reading::NothingFound;
    none.session = session;
    none.hz = from;
    due_.push_back({seekSince_ + steps * PerStep, none});
    return Sent;
}

void StandIn::cancel(uint64_t session) {
    if (seeking_) {  // it stops where it is
        const Hz span = band_.most - band_.least + band_.step;
        const int64_t passed = (clock_() - seekSince_) / PerStep;
        const int64_t off = (static_cast<int64_t>(seekFrom_) - band_.least + seekDirection_ * passed * band_.step) % span;
        at_ = static_cast<Hz>(band_.least + (off < 0 ? off + span : off));
        const uint64_t old = session_;
        for (auto i = due_.begin(); i != due_.end();) i = i->reading.session == old ? due_.erase(i) : i + 1;
        seeking_ = false;
    }
    session_ = session;
    due_.push_back({clock_(), there(at_, session)});
}

Tuner::Taken StandIn::snapshot(uint64_t session) {
    if (!plugged_) return Unavailable;
    session_ = session;
    due_.push_back({clock_() + Settle, there(at_, session)});
    return Sent;
}

void StandIn::fade(Hz hz, int level) {
    for (auto& s : list_)
        if (s.hz == hz) s.level = level;
}

void StandIn::step() {
    const Millis now = clock_();
    while (!due_.empty() && due_.front().at <= now) {
        const Reading r = due_.front().reading;
        due_.pop_front();
        if (r.session == session_ && (r.what == Reading::Locked || r.what == Reading::NoStation || r.what == Reading::NothingFound)) {
            if (r.what == Reading::Locked) at_ = r.hz;
            seeking_ = false;
            heardAt_ = now;
        }
        say_(r);
    }
    if (!plugged_ || seeking_ || now - heardAt_ < Every) return;
    for (const auto& d : due_)
        if (d.reading.session == session_) return;  // not answered yet
    const Station* s = station(at_);
    if (!s) return;
    Reading r = there(at_, session_);
    r.what = Reading::Signal;
    if (s->level < Weakest) {  // it faded: noise, no pilot, no name
        r.stereo = -1;
        r.rds.clear();
        r.sound = false;
    }
    heardAt_ = now;
    say_(r);
}

void StandIn::unplug() {
    plugged_ = false;
    due_.clear();
    seeking_ = false;
    Reading r;
    r.what = Reading::Lost;
    r.session = session_;
    say_(r);
}

void StandIn::plug() {
    plugged_ = true;
    Reading r;
    r.what = Reading::Back;
    say_(r);
}

}  // namespace ivx::fm
