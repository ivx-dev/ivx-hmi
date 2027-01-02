// A cabin sensor made of a radar that gives points: from frames to "somebody at this place".
#pragma once

#include "Frame.h"
#include "People.h"
#include "Settings.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace cabin_sensor {

class Radar : public CabinSensor {
public:
    explicit Radar(Settings settings);

    // What came from the data port, and when.
    void bytes(const std::uint8_t* data, std::size_t size, Time now);
    // The data port was opened anew.
    void reopened() { decoder_.reset(); }

    People people(Time now) override;

    // For trying a board: how the port does, nothing of who is there.
    std::uint64_t frames() const { return frames_; }
    std::uint64_t broken() const { return decoder_.broken(); }

private:
    struct Spot {
        std::optional<Time> first, last;   // the sights that belong together now
        std::optional<Time> grounds;       // the last sight that was not a single one
        std::optional<Time> moved;
        Place place;
        Seen last_sure = Seen::NotKnown;
    };
    void frame(const Frame&, Time now);
    void silence(Time now);

    const Settings settings_;
    FrameDecoder decoder_;
    std::vector<Spot> spots_;
    std::optional<Time> heard_;      // the last frame
    std::optional<Time> since_;      // well without a break since
    std::optional<std::uint32_t> number_;
    std::uint64_t frames_ = 0;
};

}  // namespace cabin_sensor
