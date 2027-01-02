// The places and the times of one installation, from a small file (config/places.conf says how it is written).
#pragma once

#include <iosfwd>
#include <string>
#include <vector>

namespace cabin_sensor {

// Metres, in the sensor's frame: x to its right as it looks, y away from it, z up.
struct Box {
    int number = 0;
    double x0 = 0, x1 = 0, y0 = 0, y1 = 0, z0 = 0, z1 = 0;
    bool holds(double x, double y, double z) const {
        return x >= x0 && x < x1 && y >= y0 && y < y1 && z >= z0 && z < z1;
    }
};

struct Settings {
    std::vector<Box> places;
    // Seconds.
    double come = 1;     // seen for so long: somebody
    double empty = 20;   // nothing seen for so long, where nobody was: empty
    double gone = 60;    // the same, where the last sure state was somebody
    double gap = 0.7;    // two sights no further apart belong together; a single one is nobody
    double still = 1;    // no movement for so long: nothing moves
    double silent = 1;   // no frame for so long: the sensor is not well
    // A sight of somebody: so many points in the box, each at least so clear.
    int points = 2;
    double snr_db = 12;
    double moving = 0.15;  // m/s
};

// False, and why in `error`: nothing is half taken.
bool read_settings(std::istream&, Settings&, std::string& error);

}  // namespace cabin_sensor
