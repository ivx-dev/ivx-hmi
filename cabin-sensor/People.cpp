#include "People.h"

#include <cstdio>

namespace cabin_sensor {

std::string line(const People& people, Time now) {
    std::string out = people.well ? "well=yes" : "well=no";
    for (const Place& p : people.places) {
        out += ' ' + std::to_string(p.number) + '=';
        out += p.seen == Seen::Somebody ? "somebody" : p.seen == Seen::Empty ? "empty" : "not-known";
        if (p.sure) {
            char age[32];
            std::snprintf(age, sizeof age, ",sure=%.1fs", Seconds(now - *p.sure).count());
            out += age;
        } else {
            out += ",sure=never";
        }
        out += !p.moves ? ",moves=not-known" : *p.moves ? ",moves=yes" : ",moves=no";
    }
    return out;
}

bool differs(const People& a, const People& b) {
    if (a.well != b.well || a.places.size() != b.places.size()) return true;
    for (std::size_t i = 0; i < a.places.size(); ++i) {
        const Place &p = a.places[i], &q = b.places[i];
        if (p.number != q.number || p.seen != q.seen || p.moves != q.moves) return true;
    }
    return false;
}

}  // namespace cabin_sensor
