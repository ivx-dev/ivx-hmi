// People seen by a cabin sensor (README.md): what whoever asks may know of one, whichever sensor it is. A place is a number
// of ours and nothing of the vehicle's. What a sensor measured (points, distances, how many) does not pass through here.
#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <vector>

namespace cabin_sensor {

using Clock = std::chrono::steady_clock;
using Time = Clock::time_point;
using Seconds = std::chrono::duration<double>;

enum class Seen { NotKnown, Empty, Somebody };

struct Place {
    int number = 0;
    Seen seen = Seen::NotKnown;
    // When the sensor last had grounds for Empty or Somebody. It stands still while Somebody is only held (a person who sits
    // still) and while the place is not known. None: it was never sure.
    std::optional<Time> sure;
    std::optional<bool> moves;  // something moves there, a person or not; none while the sensor is not well
};

struct People {
    bool well = false;  // false: every place is NotKnown
    std::vector<Place> places;
};

class CabinSensor {
public:
    virtual ~CabinSensor() = default;
    // As of `now`, which never goes back. To be asked again and again: silence is noticed here.
    virtual People people(Time now) = 0;
};

// One line, the only thing about people that may be printed or logged:
//   well=yes 1=somebody,sure=0.2s,moves=yes 2=empty,sure=0.0s,moves=no
// `sure` is how long ago; "never" and "not-known" where there is none.
std::string line(const People&, Time now);

// Whether something other than `sure` differs.
bool differs(const People&, const People&);

}  // namespace cabin_sensor
