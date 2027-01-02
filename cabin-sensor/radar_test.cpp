#include "Check.h"
#include "MadeUp.h"
#include "Radar.h"

#include <fstream>
#include <sstream>

using namespace cabin_sensor;

namespace {

Settings settings() {
    Settings s;
    s.places = {{1, -1, 0, 0.5, 1.5, -1, 1}, {2, 0, 1, 0.5, 1.5, -1, 1}};
    s.come = 1;
    s.empty = 5;
    s.gone = 30;
    return s;
}

const std::vector<Point> Nobody, AtOne{{-0.5f, 1, 0, 0.5f, 20.f}, {-0.4f, 1, 0, -0.1f, 20.f}},
    Quiet{{-0.5f, 1, 0, 0.0f, 20.f}, {-0.4f, 1, 0, 0.05f, 20.f}};

struct Run {
    explicit Run(Settings s = settings()) : radar(s) {}
    Radar radar;
    Time now = Time(std::chrono::hours(1));
    std::uint32_t number = 0;
    People last;

    void pass(double seconds) { now += std::chrono::duration_cast<Clock::duration>(Seconds(seconds)); }
    void frame(const std::vector<Point>& points) {
        pass(0.2);
        const auto b = made_up::frame(++number, points);
        radar.bytes(b.data(), b.size(), now);
        last = radar.people(now);
    }
    void frames(const std::vector<Point>& points, double seconds) {
        for (int i = static_cast<int>(seconds * 5 + 0.5); i > 0; --i) frame(points);
    }
    const Place& one() const { return last.places[0]; }
    const Place& two() const { return last.places[1]; }
};

void comes_and_goes() {
    Run r;
    r.last = r.radar.people(r.now);
    CHECK(!r.last.well && r.one().seen == Seen::NotKnown && !r.one().sure && !r.one().moves);
    r.frames(Nobody, 4);
    CHECK(r.last.well && r.one().seen == Seen::NotKnown && r.one().moves == false);  // too early to call it empty
    r.frames(Nobody, 2);
    CHECK(r.one().seen == Seen::Empty && r.two().seen == Seen::Empty && r.one().sure == r.now);

    r.frames(AtOne, 0.8);
    CHECK(r.one().seen == Seen::Empty && r.one().moves == true && *r.one().sure < r.now);
    r.frames(AtOne, 0.6);
    CHECK(r.one().seen == Seen::Somebody && r.one().sure == r.now && r.two().seen == Seen::Empty && r.two().moves == false);

    const Time seen = r.now;
    r.frames(Nobody, 29);
    CHECK(r.one().seen == Seen::Somebody && r.one().sure == seen && r.one().moves == false);  // held, and says since when
    r.frames(Nobody, 2);
    CHECK(r.one().seen == Seen::Empty && r.one().sure == r.now);
}

void sits_still() {
    Run r;
    r.frames(AtOne, 2);
    for (int i = 0; i < 30; ++i) {  // five minutes: two frames in ten seconds
        r.frames(Nobody, 9.6);
        CHECK(r.one().seen == Seen::Somebody);
        r.frames(Quiet, 0.4);
        CHECK(r.one().seen == Seen::Somebody && r.one().sure == r.now && r.one().moves == false);
    }
}

void noise() {
    Run r;
    r.frames(Nobody, 6);
    for (int i = 0; i < 50; ++i) {  // single sights, a second apart
        r.frame(AtOne);
        CHECK(r.one().seen == Seen::Empty);
        r.frames(Nobody, 1);
    }
    r.frames(AtOne, 2);
    for (int i = 0; i < 31; ++i) {  // and they do not hold somebody who has gone
        r.frame(AtOne);
        r.frames(Nobody, 0.8);
    }
    CHECK(r.one().seen == Seen::Empty);

    r.frames({AtOne[0]}, 5);  // one point is not enough
    CHECK(r.one().seen == Seen::Empty && r.one().moves == true);
    auto weak = AtOne;
    for (auto& p : weak) p.snr_db = 5.f;
    r.frames(weak, 5);
    CHECK(r.one().seen == Seen::Empty && r.one().moves == false);
    r.frames({{-0.5f, 3, 0, 1, 30.f}, {-0.5f, 3, 0, 1, 30.f}}, 5);  // outside every place
    CHECK(r.one().seen == Seen::Empty && r.two().seen == Seen::Empty);
}

void silent() {
    Run r;
    r.frames(AtOne, 2);
    r.frames(Nobody, 10);
    const Time seen = *r.one().sure;
    r.pass(0.9);
    CHECK(r.radar.people(r.now).well);
    r.pass(0.2);
    r.last = r.radar.people(r.now);
    CHECK(!r.last.well && r.one().seen == Seen::NotKnown && r.two().seen == Seen::NotKnown && !r.one().moves && r.one().sure == seen);
    r.pass(3600);
    CHECK(r.radar.people(r.now).places[0].seen == Seen::NotKnown);  // never empty
    // It is back: the hour counts for nothing, and who was last there gets the longer time.
    r.frames(Nobody, 29);
    CHECK(r.last.well && r.one().seen == Seen::NotKnown && r.two().seen == Seen::Empty);
    r.frames(Nobody, 2);
    CHECK(r.one().seen == Seen::Empty);

    // Silent between two frames, and nobody asked meanwhile.
    r.pass(10);
    r.frame(Nobody);
    CHECK(r.last.well && r.one().seen == Seen::NotKnown);

    // The same frame again and again is no life, nor are bytes that are no frame.
    r.frames(Nobody, 6);
    CHECK(r.one().seen == Seen::Empty);
    for (int i = 0; i < 10; ++i) {
        --r.number;
        r.frame(Nobody);
    }
    CHECK(!r.last.well && r.one().seen == Seen::NotKnown);
    r.frames(Nobody, 6);
    for (int i = 0; i < 10; ++i) {
        r.pass(0.2);
        auto b = made_up::frame(++r.number, AtOne);
        b.resize(b.size() / 2);
        r.radar.bytes(b.data(), b.size(), r.now);
    }
    r.last = r.radar.people(r.now);
    CHECK(!r.last.well && r.one().seen == Seen::NotKnown);
}

void lines() {
    Run r;
    CHECK(line(r.radar.people(r.now), r.now) == "well=no 1=not-known,sure=never,moves=not-known 2=not-known,sure=never,moves=not-known");
    r.frames(AtOne, 6);
    CHECK(line(r.last, r.now) == "well=yes 1=somebody,sure=0.0s,moves=yes 2=empty,sure=0.0s,moves=no");
    const People before = r.last;
    r.frame(AtOne);
    CHECK(!differs(before, r.last));
    r.frames(Quiet, 2);
    CHECK(differs(before, r.last));
}

void files(const char* path) {
    Settings s;
    std::string error;
    std::ifstream shipped(path);
    CHECK(shipped && read_settings(shipped, s, error) && s.places.size() == 5 && s.gone == 60 && s.gone > s.empty);
    const auto refused = [](const std::string& text) {
        std::istringstream in(text);
        Settings out;
        std::string why;
        return !read_settings(in, out, why) && !why.empty() && out.places.empty();
    };
    CHECK(refused("") && refused("come 1\n") && refused("place 1 0 1 0 1 0\n") && refused("place 1 0 1 0 1 0 1 2\n"));
    CHECK(refused("place 1 1 0 0 1 0 1\n") && refused("place 1 0 1 0 1 0 nan\n"));
    CHECK(refused("place 1 0 1 0 1 0 1\nplace 1 2 3 0 1 0 1\n") && refused("place 1 0 2 0 1 0 1\nplace 2 1 3 0 1 0 1\n"));
    CHECK(refused("place 1 0 1 0 1 0 1\ncome 0\n") && refused("place 1 0 1 0 1 0 1\ncome -1\n") && refused("place 1 0 1 0 1 0 1\nwhat 1\n"));
    CHECK(refused("place 1 0 1 0 1 0 1\npoints 1.5\n") && refused("place 1 0 1 0 1 0 1\nempty 9\ngone 3\n"));
}

}  // namespace

int main(int argc, char** argv) {
    comes_and_goes();
    sits_still();
    noise();
    silent();
    lines();
    files(argc > 1 ? argv[1] : "cabin-sensor/config/places.conf");
    if (!failed) std::puts("PASS comes, goes, sits still, noise, silence, the line, the file of places");
    return failed != 0;
}
