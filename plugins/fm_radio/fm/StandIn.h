#pragma once

#include "Fm.h"

#include <deque>
#include <string>
#include <vector>

// A tuner of invented stations, each with its strength, in place of a receiver: there is none (IVX-INF 4.2, the
// RTL-SDR row: "One owner opens the dongle"; RtlSdr.h). It answers later, as a tuner does, when step() is called, and it
// can be unplugged. It makes no sound: `sound` says whether its station would have some.
namespace ivx::fm {

struct Station {
    Hz hz;
    std::string rds;  // empty: it sends no name
    int level;        // 0..100 at the aerial
    bool stereo;
    bool sound;       // false: a carrier and silence
};
std::vector<Station> stations();  // invented, on eu-fm's grid

class StandIn : public Tuner {
public:
    static constexpr Millis Settle = 120;  // a tune, before it says what is there
    static constexpr Millis PerStep = 20;  // a seek, for each step of the band it passes
    static constexpr Millis Every = 1000;  // what it hears, while it is at a station
    static constexpr int Weakest = 25;     // below it a station is noise: no station

    StandIn(Band band, Clock clock, std::function<void(const Reading&)> say, std::vector<Station> list = stations());

    Taken tune(Hz hz, uint64_t session) override;
    Taken seek(Hz from, int direction, uint64_t session) override;
    Taken snapshot(uint64_t session) override;
    void cancel(uint64_t session) override;
    void mute(bool on) override { muted_ = on; }

    void step();  // says what is due
    void unplug();
    void plug();

    // For tests: what it was asked.
    int dispatched() const { return dispatched_; }
    bool muted() const { return muted_; }
    Hz at() const { return at_; }
    void fade(Hz hz, int level);  // a station grows weak, or strong again

private:
    struct Due {
        Millis at;
        Reading reading;
    };
    Reading there(Hz hz, uint64_t session) const;
    const Station* station(Hz hz) const;

    const Band band_;
    const Clock clock_;
    const std::function<void(const Reading&)> say_;
    std::vector<Station> list_;
    std::deque<Due> due_;
    bool plugged_ = true, muted_ = true;
    Hz at_;
    uint64_t session_ = 0;
    Millis heardAt_ = 0;
    // A seek under way: from where, which way, since when.
    bool seeking_ = false;
    Hz seekFrom_ = 0;
    int seekDirection_ = 0;
    Millis seekSince_ = 0;
    int dispatched_ = 0;
};

}  // namespace ivx::fm
