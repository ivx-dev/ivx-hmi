#include "Settings.h"

#include <cmath>
#include <istream>
#include <sstream>

namespace cabin_sensor {
namespace {

bool overlap(const Box& a, const Box& b) {
    return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1 && a.z0 < b.z1 && b.z0 < a.z1;
}

}  // namespace

bool read_settings(std::istream& in, Settings& out, std::string& error) {
    Settings s;
    std::string text;
    int line = 0;
    const auto fail = [&](const std::string& why) {
        error = "line " + std::to_string(line) + ": " + why;
        return false;
    };
    while (std::getline(in, text)) {
        ++line;
        std::istringstream words(text.substr(0, text.find('#')));
        std::string word, rest;
        if (!(words >> word)) continue;
        if (word == "place") {
            Box b;
            if (!(words >> b.number >> b.x0 >> b.x1 >> b.y0 >> b.y1 >> b.z0 >> b.z1) || words >> rest)
                return fail("place NUMBER x x y y z z");
            if (!(b.x0 < b.x1 && b.y0 < b.y1 && b.z0 < b.z1)) return fail("each pair is the smaller, then the larger");
            for (const Box& other : s.places) {
                if (other.number == b.number) return fail("a place twice");
                if (overlap(other, b)) return fail("two places overlap: a point would be in both");
            }
            s.places.push_back(b);
            continue;
        }
        double value;
        if (!(words >> value) || words >> rest || !std::isfinite(value) || value <= 0)
            return fail("a name and one number above 0");
        if (word == "come") s.come = value;
        else if (word == "empty") s.empty = value;
        else if (word == "gone") s.gone = value;
        else if (word == "gap") s.gap = value;
        else if (word == "still") s.still = value;
        else if (word == "silent") s.silent = value;
        else if (word == "snr_db") s.snr_db = value;
        else if (word == "moving") s.moving = value;
        else if (word == "points" && value == std::floor(value) && value <= 1000) s.points = static_cast<int>(value);
        else return fail("not known: " + word);
    }
    if (in.bad()) return fail("cannot be read");
    if (s.places.empty()) return fail("no place");
    if (s.gone < s.empty) return fail("gone is not shorter than empty");
    out = s;
    return true;
}

}  // namespace cabin_sensor
