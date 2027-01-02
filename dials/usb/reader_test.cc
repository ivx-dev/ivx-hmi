// The two dials over ptys (Pty.hh). The clock is the test's: how late a move is does not depend on how busy this machine is.
#include "dials/usb/Pty.hh"
#include "dials/usb/Reader.hh"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>

using namespace ivx::dial;
namespace fs = std::filesystem;

static int failed = 0;
#define CHECK(what) ((what) ? void() : (std::printf("FAIL line %d: %s\n", __LINE__, #what), void(++failed)))

// At the end of each case.
#define PASS(what) do { if (failed == seen) std::puts("PASS " what); seen = failed; } while (false)
static int seen = 0;

namespace {

struct Car {
    explicit Car(const char* test) : home(fs::path(std::getenv("TEST_TMPDIR") ? std::getenv("TEST_TMPDIR") : ".") / test) {
        fs::remove_all(home);
        fs::create_directories(home / "ports");
        start();
    }

    void start() {
        reader.reset();
        reader = std::make_unique<Reader>(
            ports(), kept(), [this](Side side, Kind kind, int64_t when) { made = when, told += side == Side::Left ? "L" : "R", told += kind == Kind::Back ? "- " : kind == Kind::Pressed ? "! " : "+ "; },
            [this](bool, const std::string& what) { said += what + "\n"; }, [this] { return now; });
    }
    std::string ports() const { return (home / "ports").string(); }
    std::string kept() const { return (home / "sides").string(); }
    std::string link(const char* name) const { return (home / "ports" / name).string(); }
    std::string keptText() const {
        std::ifstream f(kept());
        std::stringstream s;
        s << f.rdbuf();
        return s.str();
    }
    void keep(const std::string& text) {
        std::ofstream(kept()) << text;
        start();  // it is read when the reader starts
    }

    void turn() {
        for (auto* d : dials) d->run(now);
        reader->step(1);
    }
    // Until it is so, on the real clock; the test's goes only by `by` ms each time.
    template <class Done>
    bool until(Done done, int by = 0) {
        for (const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(20); std::chrono::steady_clock::now() < end; now += by) {
            turn();
            if (done()) return true;
        }
        return false;
    }
    // So many ms of a quiet car.
    void pass(int ms) {
        for (int i = 0; i < ms; i += 50) {
            now += 50;
            for (int j = 0; j < 4; ++j) turn();
        }
    }
    // All that was said so far has been read and answered, and the clocks are compared: a beat has gone there and back.
    void meet() { pass(1500); }
    // A fresh move of `d` comes through, and so has all that was before it. What was told before it.
    std::string before(PtyDial& d, const char* mark) {
        d.moved(Kind::Pressed, now);
        const bool came = until([&] { return told.size() >= 3 && told.compare(told.size() - 3, 3, mark) == 0; });
        if (!came) return "it did not come; told: " + told;
        told.resize(told.size() - 3);
        return std::exchange(told, "");
    }

    fs::path home;
    int64_t now = 5000000000;  // beyond 32 bits
    int64_t made = 0;  // the last move
    std::string told, said;
    std::vector<PtyDial*> dials;
    std::unique_ptr<Reader> reader;
};

constexpr const char* A = "dial-0200000000aa";
constexpr const char* B = "dial-0200000000bb";
constexpr const char* C = "dial-0200000000cc";
const std::string Sides = std::string("left ") + A + "\nright " + B + "\n";

void asked() {
    Car car("asked");
    PtyDial b(B, car.link("ttyACM0"), 7);  // the right one is plugged in first
    car.dials = {&b};
    CHECK(car.until([&] { return car.reader->asks() == Reader::Asks::OtherDial; }, 50));
    car.meet();
    CHECK(b.dial.face().title == "Connect the other dial" && b.dial.face().side == Side::None);
    b.moved(Kind::Pressed, car.now);
    car.meet();
    CHECK(car.told.empty() && car.keptText().empty());

    PtyDial a(A, car.link("ttyACM1"), 4000000000u);
    car.dials = {&b, &a};
    CHECK(car.until([&] { return car.reader->asks() == Reader::Asks::PressLeft; }, 50));
    b.moved(Kind::Pressed, car.now);  // sooner than anybody can have read it
    for (int i = 0; i < 20; ++i) car.turn();
    CHECK(car.reader->asks() == Reader::Asks::PressLeft);
    car.meet();
    CHECK(a.dial.face().title == "Press the left dial" && b.dial.face().title == "Press the left dial");
    for (auto* d : car.dials) d->moved(Kind::Forward, car.now), d->moved(Kind::Back, car.now);
    car.meet();
    CHECK(car.reader->asks() == Reader::Asks::PressLeft && car.told.empty() && car.keptText().empty());  // a turn settles nothing
    a.moved(Kind::Pressed, car.now);
    CHECK(car.until([&] { return car.reader->asks() == Reader::Asks::Nothing; }));
    CHECK(car.keptText() == Sides && car.told.empty());  // the answer is no move
    CHECK(car.until([&] { return a.dial.face().side == Side::Left && b.dial.face().side == Side::Right; }));
    CHECK(a.dial.face().title.empty());
    b.moved(Kind::Back, car.now);
    CHECK(car.before(b, "R! ") == "R- ");
    a.moved(Kind::Forward, car.now);
    CHECK(car.before(a, "L! ") == "L+ ");
    PASS("DIALS-USB-1 nothing is told and nothing kept before the left one is pressed; then by name, not by the order of plugging");
}

void plugged() {
    Car car("plugged");
    car.keep(Sides);
    PtyDial a(A, car.link("ttyACM0"), 1), b(B, car.link("ttyACM1"), 2);
    car.dials = {&a, &b};
    car.reader->show(Side::Left, "Volume", Value{1250, 0, 10000});
    car.reader->light(true, false);
    car.meet();
    CHECK(car.reader->asks() == Reader::Asks::Nothing && car.before(a, "L! ").empty() && car.before(b, "R! ").empty());
    a.unplug();
    b.unplug();
    CHECK(car.until([&] { return car.said.find(std::string(B) + " is unplugged") != std::string::npos && car.said.find(std::string(A) + " is unplugged") != std::string::npos; }));
    a.moved(Kind::Forward, car.now);  // a hand on one that is not plugged in
    car.pass(1000);
    b.plug(3);  // now the other one first
    car.meet();
    CHECK(car.before(b, "R! ").empty());  // one alone works
    a.plug(4);
    car.meet();
    CHECK(car.before(a, "L! ").empty() && car.before(b, "R! ").empty() && car.reader->asks() == Reader::Asks::Nothing);
    CHECK((a.dial.face() == Face{Side::Left, "Volume", Value{1250, 0, 10000}, true, false}));  // it is told again
    CHECK((b.dial.face() == Face{Side::Right, "", {}, true, false}));
    PASS("DIALS-USB-2 unplugged and plugged again in the other order: the same sides, shown again, no old move");
}

void again() {
    Car car("again");
    car.keep(Sides);
    PtyDial a(A, car.link("ttyACM0"), 1), b(B, car.link("ttyACM1"), 2);
    car.dials = {&a, &b};
    car.meet();
    CHECK(car.before(a, "L! ").empty());

    car.reader.reset();  // the unit's side ends; the dials are turned meanwhile
    for (int i = 0; i < 20; ++i) a.moved(Kind::Forward, car.now), a.write("forward " + std::to_string(a.clock(car.now)) + "\n");
    a.write("forw");
    car.now += 2000;
    car.start();
    car.meet();
    CHECK(car.before(a, "L! ").empty() && car.before(b, "R! ").empty() && car.reader->asks() == Reader::Asks::Nothing);
    CHECK(a.dial.face().side == Side::Left);

    a.start(uint32_t(car.now));  // the board's side starts anew, with its USB still there: its clock stands at 0
    CHECK(car.until([&] { return a.dial.face().side == Side::Left; }));
    car.meet();
    a.moved(Kind::Back, car.now);
    CHECK(car.before(a, "L! ") == "L- " && car.before(b, "R! ").empty());

    car.dials = {&b};  // the board hangs: it is not there, and is there again when it speaks
    car.pass(5000);
    a.moved(Kind::Back, car.now - 1000);
    car.dials = {&a, &b};
    car.meet();
    CHECK(car.before(a, "L! ").empty());
    CHECK(a.heard.size() < 4000);

    car.now += 40ll * 24 * 3600 * 1000;  // the dial's clock goes round
    car.meet();
    CHECK(car.before(a, "L! ").empty());
    car.now += 20ll * 24 * 3600 * 1000;
    car.meet();
    CHECK(car.before(a, "L! ").empty());
    PASS("DIALS-USB-3 either side starts anew: no question, no old move, the next one comes through");
}

void oneName() {
    Car car("name");
    car.keep(Sides);
    PtyDial a(A, car.link("ttyACM0"), 1), b(A, car.link("ttyACM1"), 2);
    car.dials = {&a, &b};
    car.meet();
    CHECK(car.reader->asks() == Reader::Asks::OneName && a.dial.face().title == "Two with one name" && b.dial.face().title == "Two with one name");
    for (auto* d : car.dials) d->moved(Kind::Forward, car.now), d->moved(Kind::Pressed, car.now);
    car.meet();
    CHECK(car.told.empty() && car.keptText() == Sides);
    b.unplug();
    CHECK(car.until([&] { return car.reader->asks() != Reader::Asks::OneName; }));
    car.meet();
    CHECK(car.before(a, "L! ").empty());
    PASS("DIALS-USB-4 two with one name: neither is used, and it is said; one unplugged, the other works");
}

void fast() {
    Car car("fast");
    car.keep(Sides);
    PtyDial a(A, car.link("ttyACM0"), 1), b(B, car.link("ttyACM1"), 2);
    car.dials = {&a, &b};
    car.meet();
    std::string want;
    size_t lefts = 0, rights = 0;
    for (int i = 0; i < 500; ++i) {  // both at once, 500 notches a second each
        const auto kind = i % 7 == 3 ? Kind::Back : Kind::Forward;
        a.moved(kind, car.now), b.moved(Kind::Forward, car.now);
        want += kind == Kind::Back ? "L- " : "L+ ";
        car.now += 2;
        car.turn();
    }
    CHECK(car.until([&] { return car.told.size() >= 3000; }));
    std::string left;
    for (size_t i = 0; i + 2 < car.told.size(); i += 3) car.told[i] == 'L' ? (++lefts, left += car.told.substr(i, 3)) : std::string(), rights += car.told[i] == 'R';
    CHECK(lefts == 500 && rights == 500 && left == want);
    car.told.clear();

    for (int i = 0; i < 20; ++i) a.moved(Kind::Forward, car.now);  // the reader stands still, for less than is late
    a.run(car.now);
    car.now += 250;
    CHECK(car.before(a, "L! ").size() == 60);

    for (int i = 0; i < 20; ++i) a.moved(Kind::Forward, car.now);  // and for more
    a.run(car.now);
    car.now += 400;
    for (int i = 0; i < 3; ++i) a.moved(Kind::Back, car.now);
    CHECK(car.before(a, "L! ") == "L- L- L- ");
    CHECK(car.said.find("20 moves of a dial came too late") != std::string::npos);

    for (int i = 0; i < 20; ++i) a.moved(Kind::Forward, car.now);  // the board stands still
    car.now += 400;
    for (int i = 0; i < 3; ++i) a.moved(Kind::Back, car.now);
    CHECK(car.before(a, "L! ") == "L- L- L- ");

    a.run(car.now);
    car.now += 60000;  // a long one: the first turn after it counts, without waiting for the next beat
    a.moved(Kind::Back, car.now);
    CHECK(car.before(a, "L! ") == "L- ");
    PASS("DIALS-USB-5 fast turning of both: no notch lost, each in its order; after a stall none older than 300 ms, and the new ones all");
}

void broken() {
    Car car("broken");
    car.keep(Sides);
    PtyDial a(A, car.link("ttyACM0"), 1), b(B, car.link("ttyACM1"), 2);
    car.dials = {&a, &b};
    car.meet();
    const auto ms = std::to_string(a.clock(car.now));
    const std::string all[] = {
        "forward", "forward " + ms + " 1", "Forward " + ms, "forward  " + ms, " forward " + ms, "forward " + ms + "x", "forward " + ms + std::string(80, ' '),
        "forward -5", "forward 99999999999", "forward " + std::to_string(a.clock(car.now) + 100000),  // no time, and one to come
        "left " + ms, "beat 1", "beat x y", "hello 1 0.1.0", "hello 1 0.1.0 Dial", std::string("hello one 0.1.0 ") + B,
        "", std::string("\xff\xfe\0\x01", 4), std::string(2500, 'x')};
    for (const auto& line : all)
        a.write(line + "\n");
    CHECK(car.before(a, "L! ").empty());
    a.write("back " + ms + "\r\n");
    CHECK(car.before(a, "L! ") == "L- ");
    CHECK(car.reader->asks() == Reader::Asks::Nothing && car.keptText() == Sides);

    a.write(std::string("hello 2 9.0 ") + A + "\n");  // one of a later protocol
    CHECK(car.until([&] { return car.said.find("speaks protocol 2") != std::string::npos; }));
    a.moved(Kind::Forward, car.now);
    for (int i = 0; i < 20; ++i) car.turn();
    CHECK(car.told.empty());

    car.reader.reset();
    for (const std::string& file : {std::string("left ") + A + "\n", std::string("left ") + A + "\nright " + A + "\n", std::string("right ") + A + "\nleft " + B + "\n", Sides + "more\n", std::string("\0\0\0", 3)}) {
        car.said.clear();
        car.keep(file);
        car.meet();
        CHECK(car.reader->asks() == Reader::Asks::PressLeft && car.said.find("cannot be read") != std::string::npos);
    }
    PASS("DIALS-USB-6 a broken line, one too long, an unknown one, another protocol, a broken file: nothing of it is taken");
}

// For the System UI: which are there, and when a move was made.
void said() {
    Car car("said");
    car.keep(Sides);
    PtyDial a(A, car.link("ttyACM0"), 1), b(B, car.link("ttyACM1"), 2);
    car.dials = {&a};
    CHECK(!car.reader->there(Side::Left) && !car.reader->there(Side::None));
    car.meet();
    CHECK(car.reader->there(Side::Left) && !car.reader->there(Side::Right) && !car.reader->there(Side::None));
    car.dials = {&a, &b};
    car.meet();
    CHECK(car.reader->there(Side::Left) && car.reader->there(Side::Right));
    const auto made = car.now;
    a.moved(Kind::Forward, made);
    a.run(car.now);
    car.now += 200;  // it waited in the port
    CHECK(car.until([&] { return car.told == "L+ "; }));
    CHECK(car.made <= made && made - car.made <= 100);  // never said to be younger than it is; the test's clock goes by 50 ms
    car.dials = {&b};
    car.pass(4000);
    CHECK(!car.reader->there(Side::Left) && car.reader->there(Side::Right));
    PASS("DIALS-USB-10 it knows which of the two are there, and of a move when it was made, not when it came");
}

void replaced() {
    Car car("replaced");
    car.keep(Sides);
    PtyDial a(A, car.link("ttyACM0"), 1), c(C, car.link("ttyACM1"), 2);
    car.dials = {&a, &c};
    car.meet();
    CHECK(car.reader->asks() == Reader::Asks::PressLeft && car.keptText() == Sides);
    a.moved(Kind::Pressed, car.now);
    CHECK(car.until([&] { return car.reader->asks() == Reader::Asks::Nothing; }));
    CHECK(car.keptText() == std::string("left ") + A + "\nright " + C + "\n");
    CHECK(car.before(c, "R! ").empty());
    PtyDial b(B, car.link("ttyACM2"), 3);  // a third one is for nothing
    car.dials = {&a, &c, &b};
    car.meet();
    b.moved(Kind::Forward, car.now);
    car.meet();
    CHECK(b.dial.face().title == "One dial too many" && car.before(a, "L! ").empty() && car.before(c, "R! ").empty());
    PASS("DIALS-USB-7 a dial is exchanged: it is asked again, and the new pair is kept; a third is for nothing");
}

void shown() {
    Car car("shown");
    car.keep(Sides);
    PtyDial a(A, car.link("ttyACM0"), 1), b(B, car.link("ttyACM1"), 2);
    car.dials = {&a, &b};
    car.meet();
    a.heard.clear();
    car.reader->show(Side::Left, "Temperature\n\x01 of the left side of the car, that is a long title", Value{2150, 1600, 2800});
    car.reader->light(false, true);
    CHECK(car.until([&] { return a.dial.face().asleep && b.dial.face().asleep; }));
    CHECK((a.dial.face() == Face{Side::Left, "Temperature of the left side of the car, that is", Value{2150, 1600, 2800}, false, true}));
    CHECK(a.heard == "title Temperature of the left side of the car, that is\nvalue 21.5 16 28\nasleep yes\n");  // what has changed, once
    car.reader->show(Side::Left, "Volume", Value{5, 3, 3});  // no range
    CHECK(car.until([&] { return a.dial.face().title == "Volume" && !a.dial.face().value; }));
    CHECK(b.dial.face().title.empty());
    a.heard.clear();
    car.reader->show(Side::Left, "Volume", Value{4500, 0, 10000}, "Muted", false);  // in words, and a turn is for nothing
    CHECK(car.until([&] { return !a.dial.face().turns; }));
    CHECK(a.heard == "words Muted\nvalue 45 0 100\nturns no\n" && a.dial.face().words == "Muted");
    car.reader->show(Side::Left, "Volume", Value{4500, 0, 10000}, "45 %");
    CHECK(car.until([&] { return a.dial.face().words == "45 %" && a.dial.face().turns; }));
    PASS("DIALS-USB-8 a dial shows what it is told, and is told only what has changed");
}

}  // namespace

int main() {
    asked();
    plugged();
    again();
    oneName();
    fast();
    broken();
    said();
    replaced();
    shown();
    return failed != 0;
}
