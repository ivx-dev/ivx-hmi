#include "Radar.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace cabin_sensor {

Radar::Radar(Settings settings) : settings_(std::move(settings)) {
    for (const Box& box : settings_.places) {
        Spot spot;
        spot.place.number = box.number;
        spots_.push_back(spot);
    }
}

void Radar::bytes(const std::uint8_t* data, std::size_t size, Time now) {
    for (const Frame& f : decoder_.feed(data, size)) frame(f, now);
}

// Not well: nothing is known, and no time without a sight counts as time without a person.
void Radar::silence(Time now) {
    if (!since_ || Seconds(now - *heard_).count() < settings_.silent) return;
    since_.reset();
    for (Spot& s : spots_) {
        s.first.reset();
        s.last.reset();
        s.moved.reset();
        s.place.seen = Seen::NotKnown;
    }
}

void Radar::frame(const Frame& f, Time now) {
    silence(now);
    if (number_ == f.number) return;  // the same once more: the board hangs, and this is no sign of life
    number_ = f.number;
    ++frames_;
    heard_ = now;
    if (!since_) since_ = now;

    for (std::size_t i = 0; i < spots_.size(); ++i) {
        const Box& box = settings_.places[i];
        Spot& s = spots_[i];
        int points = 0;
        bool moves = false;
        for (const Point& p : f.points) {
            if (!box.holds(p.x, p.y, p.z) || (p.snr_db && *p.snr_db < settings_.snr_db)) continue;
            ++points;
            moves = moves || std::fabs(p.speed) >= settings_.moving;
        }
        if (moves) s.moved = now;
        if (points >= settings_.points) {
            if (s.last && Seconds(now - *s.last).count() <= settings_.gap) s.grounds = now;
            else s.first = now;
            s.last = now;
            if (s.grounds == now && (s.place.seen == Seen::Somebody || Seconds(now - *s.first).count() >= settings_.come)) {
                s.place.seen = s.last_sure = Seen::Somebody;
                s.place.sure = now;
            }
        } else if (!s.last || Seconds(now - *s.last).count() > settings_.gap) {
            const Time quiet = s.grounds ? std::max(*s.grounds, *since_) : *since_;
            const double wait = s.last_sure == Seen::Somebody ? settings_.gone : settings_.empty;
            if (s.place.seen == Seen::Empty || Seconds(now - quiet).count() >= wait) {
                s.place.seen = s.last_sure = Seen::Empty;
                s.place.sure = now;
            }
        }
    }
}

People Radar::people(Time now) {
    silence(now);
    People out;
    out.well = since_.has_value();
    for (Spot& s : spots_) {
        s.place.moves.reset();
        if (since_) s.place.moves = s.moved && Seconds(now - *s.moved).count() < settings_.still;
        out.places.push_back(s.place);
    }
    return out;
}

}  // namespace cabin_sensor
