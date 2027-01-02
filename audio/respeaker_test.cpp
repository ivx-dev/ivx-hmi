// The ReSpeaker array's parameters (Respeaker.h): set when it appears, read back at every look, held after two good
// looks, tried again while they do not hold, set again when lost or replugged; nothing where there is none. Against a fake device that keeps what it is sent as the
// XVF-3000 does (the maker's encoding), forgets it at a replug, and can be made to keep its own.
#include "Respeaker.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <map>
#include <mutex>
#include <thread>
#include <sys/stat.h>
#include <unistd.h>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

using namespace ivx::audio::respeaker;

// The array's defaults, as pi4-nuc-5's read on 30 December 2026: its gain on, and grown.
const std::map<std::string, double> Defaults = {{"AGCONOFF", 1}, {"AGCGAIN", 23.72}, {"ECHOONOFF", 1}};

struct Fake final : Usb {
    std::string at = "/dev/bus/usb/001/005";
    bool stubborn = false;  // writes taken, nothing kept (a firmware that refuses)
    bool dead = false;      // there, but no transfer is answered (a hung array): each would wait its timeout
    int writes = 0, reads = 0, tries = 0;
    std::map<std::pair<uint16_t, uint8_t>, std::vector<uint8_t>> kept;  // (id, offset) → the 8 bytes a read gives

    void forget() {
        kept.clear();
        for (const auto& [name, v] : Defaults) keep(*param(name), v);
    }
    void keep(const Param& p, double v) {
        std::vector<uint8_t> b(8);
        int32_t m, e = 0;
        if (p.integer) m = int32_t(std::lround(v));
        else {  // as the device answers a float: mantissa and exponent
            int x;
            const double f = std::frexp(v, &x);
            m = int32_t(std::lround(f * (1 << 30)));
            e = x - 30;
        }
        std::memcpy(b.data(), &m, 4);
        std::memcpy(b.data() + 4, &e, 4);
        kept[{p.id, p.offset}] = b;
    }
    Fake() { forget(); }
    std::string present() override { return at; }
    bool write(uint16_t index, const std::vector<uint8_t>& b) override {
        if (at.empty() || b.size() != 12) return false;
        tries++;
        if (dead) return false;
        writes++;
        uint32_t off, raw, type;
        std::memcpy(&off, b.data(), 4);
        std::memcpy(&raw, b.data() + 4, 4);
        std::memcpy(&type, b.data() + 8, 4);
        for (const auto& p : params())
            if (p.id == index && p.offset == off) {
                CHECK(type == (p.integer ? 1u : 0u));
                float f;
                std::memcpy(&f, &raw, 4);
                if (!stubborn) keep(p, p.integer ? double(int32_t(raw)) : double(f));
                return true;
            }
        return false;
    }
    bool read(uint16_t value, uint16_t index, uint8_t reply[8]) override {
        if (at.empty()) return false;
        tries++;
        if (dead) return false;
        reads++;
        const uint8_t off = value & 0x3f;
        CHECK(value & 0x80);
        const auto it = kept.find({index, off});
        if (it == kept.end()) {
            std::memset(reply, 0, 8);
            return true;
        }
        std::memcpy(reply, it->second.data(), 8);
        return true;
    }
};

struct Lines {
    std::vector<std::pair<Array::Level, std::string>> said;
    Array::Say say() {
        return [this](Array::Level l, const std::string& s) { said.emplace_back(l, s); };
    }
    bool last(Array::Level l, const char* has) const {
        return !said.empty() && said.back().first == l && said.back().second.find(has) != std::string::npos;
    }
};

Values board() { return readConfig("# the Pi's\nAGCONOFF=0\nAGCGAIN=1\n").values; }

// The encoding is the maker's: bytes as respeaker's tuning.py packs them, as the array on pi4-nuc-5 took them.
void encoding() {
    const Param& agc = *param("AGCONOFF");
    const Param& gain = *param("AGCGAIN");
    CHECK(agc.id == 19 && agc.offset == 0 && gain.id == 19 && gain.offset == 3);
    const std::vector<uint8_t> off = {0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0};
    CHECK(writePayload(agc, 0) == off);
    const std::vector<uint8_t> one = {3, 0, 0, 0, 0x00, 0x00, 0x80, 0x3f, 0, 0, 0, 0};  // 1.0f
    CHECK(writePayload(gain, 1) == one);
    CHECK(readValue(agc) == 0xC0 && readValue(gain) == 0x83);
    const uint8_t reply[8] = {0x00, 0x00, 0x00, 0x40, 0xe2, 0xff, 0xff, 0xff};  // 2^30 * 2^-30
    CHECK(decode(gain, reply) == 1.0);
    std::puts("PASS the transfers are the maker's: {offset, value, type}, wValue 0x80|offset(|0x40), mantissa*2^exponent");
}

void config() {
    const auto c = readConfig("AGCONOFF=0\nAGCGAIN = 1 # fixed\n\nBASS=3\nAGCONOFF=2\nAGCGAIN=loud\nAGCTIME\nAGCONOFF=0.5\nAGCGAIN=nan\n");
    CHECK(c.values.size() == 2 && c.values[0].first == param("AGCONOFF") && c.values[1].second == 1);
    CHECK(c.problems.size() == 6 && c.problems[5].find("line 9") != std::string::npos);
    CHECK(c.problems[0].find("line 4") != std::string::npos && c.problems[0].find("BASS") != std::string::npos);
    CHECK(c.problems[1].find("outside") != std::string::npos);
    std::puts("PASS the board's file: the table's names only, in range; every other line says why it was not taken");
}

// Found: set and read back; held only at the next good look (two in a row); then read back at every look, nothing
// written again, nothing more said.
void setOnce() {
    Fake usb;
    Lines l;
    Array a(usb, board(), l.say());
    CHECK(!a.tick(0) && !a.holds());
    CHECK(l.said.size() == 1 && l.last(Array::Level::Info, "values set AGCONOFF=0 AGCGAIN=1; read back AGCONOFF=0 AGCGAIN=1"));
    CHECK(a.stateJson() == R"({"array":"not held","at":"/dev/bus/usb/001/005","values":{"AGCONOFF":0,"AGCGAIN":1}})");
    CHECK(a.tick(2000) && a.holds() && l.said.size() == 2 && l.last(Array::Level::Info, "values hold (AGCONOFF=0 AGCGAIN=1)"));
    CHECK(a.stateJson() == R"({"array":"held","at":"/dev/bus/usb/001/005","values":{"AGCONOFF":0,"AGCGAIN":1}})");
    const int w = usb.writes, r = usb.reads;
    for (long t = 4000; t < 20000; t += Array::TickMs) CHECK(a.tick(t));
    CHECK(usb.writes == w && usb.reads == r + 8 * 2 && l.said.size() == 2);
    std::puts("PASS found: set, read back, held at the second good look; then only read back, silent");
}

// Lost in place (a USB reset, the firmware's own restart: the same place on the bus, back at its defaults): not held
// at the very look that reads it, an Error, set again, held again after two good looks.
void lostInPlace() {
    Fake usb;
    Lines l;
    Array a(usb, board(), l.say());
    a.tick(0);
    CHECK(a.tick(2000));
    usb.forget();
    CHECK(!a.tick(4000) && !a.holds());
    CHECK(l.said[2].first == Array::Level::Error && l.said[2].second.find("values were lost (AGCONOFF, AGCGAIN") != std::string::npos);
    CHECK(l.last(Array::Level::Info, "values set") && a.stateJson().find(R"("array":"not held")") != std::string::npos);
    CHECK(a.tick(6000) && l.last(Array::Level::Info, "values hold"));
    std::puts("PASS lost at the same place: not held at once, an Error, set again, held after two good looks");
}

// A value that does not hold: an Error that names it and what it means, and tries again later, waiting longer each
// time; once it holds, Info lines.
void notHeld() {
    Fake usb;
    usb.stubborn = true;
    Lines l;
    Array a(usb, board(), l.say());
    CHECK(!a.tick(0));
    CHECK(l.last(Array::Level::Error, "do not hold (AGCONOFF, AGCGAIN)") && l.last(Array::Level::Error, "read back AGCONOFF=1"));
    CHECK(l.last(Array::Level::Error, "echo canceller then takes away nothing") && l.last(Array::Level::Error, "shipped levels"));
    CHECK(a.stateJson() == R"({"array":"not held","at":"/dev/bus/usb/001/005","values":{"AGCONOFF":1,"AGCGAIN":23.72}})");
    const int w = usb.writes;
    CHECK(!a.tick(1000) && usb.writes == w);  // not before its wait
    CHECK(!a.tick(2000) && usb.writes > w);
    const int w2 = usb.writes;
    CHECK(!a.tick(5000) && usb.writes == w2);  // the second wait is 4 s
    usb.stubborn = false;
    CHECK(!a.tick(6000) && l.last(Array::Level::Info, "values set"));
    CHECK(a.tick(8000) && l.last(Array::Level::Info, "values hold"));
    std::puts("PASS not held: an Error naming it and its meaning, tried again after 2 s, 4 s, ...; then held");
}

// Failing again and again, or lost and set again and again: the first Error at once, then at most one a minute.
void errorsOnceAMinute() {
    Fake usb;
    usb.stubborn = true;
    Lines l;
    Array a(usb, board(), l.say());
    for (long t = 0; t < 600000; t += Array::TickMs) a.tick(t);
    int errors = 0;
    for (const auto& [lvl, line] : l.said) errors += lvl == Array::Level::Error;
    CHECK(errors >= 9 && errors <= 11);  // ten minutes
    usb.stubborn = false;
    l.said.clear();
    long t = 600000;
    while (!a.holds()) a.tick(t += Array::TickMs);
    for (int i = 0; i < 30; i++) CHECK(a.tick(t += Array::TickMs));  // a quiet minute
    // flapping: lost, set, lost, set... in under a minute: one Error
    l.said.clear();
    for (int i = 0; i < 10; i++) {
        usb.forget();
        a.tick(t += Array::TickMs);
        a.tick(t += Array::TickMs);
    }
    errors = 0;
    for (const auto& [lvl, line] : l.said) errors += lvl == Array::Level::Error;
    CHECK(errors == 1);
    std::puts("PASS a run of failures or losses: one Error at its start, then at most one a minute");
}

// No array: nothing sent, nothing said (the VM, a PC). It appears: set. Replugged (another place on the bus, back at
// its defaults): set again. Gone: one line.
void absentAndReplug() {
    Fake usb;
    usb.at = "";
    Lines l;
    Array a(usb, board(), l.say());
    for (long t = 0; t < 10000; t += Array::TickMs) CHECK(!a.tick(t));
    CHECK(l.said.empty() && usb.writes == 0 && usb.reads == 0 && a.stateJson() == R"({"array":"gone"})");
    usb.at = "/dev/bus/usb/001/005";
    CHECK(!a.tick(10000) && a.tick(12000) && l.said.size() == 2);
    usb.at = "";
    CHECK(!a.tick(14000) && l.last(Array::Level::Info, "is gone") && a.stateJson() == R"({"array":"gone"})");
    usb.forget();
    usb.at = "/dev/bus/usb/001/006";
    CHECK(!a.tick(16000) && l.last(Array::Level::Info, "at /dev/bus/usb/001/006: values set"));
    CHECK(a.tick(18000));
    // a replug between two looks: another place: not held at once, set again
    usb.forget();
    usb.at = "/dev/bus/usb/001/007";
    CHECK(!a.tick(20000) && l.last(Array::Level::Info, "at /dev/bus/usb/001/007: values set") && a.tick(22000));
    std::puts("PASS no array: silent, gone; found, gone, replugged: set again each time, held after two good looks");
}

// No values (a board's file with none): nothing is sent to the array.
void nothingToSet() {
    Fake usb;
    Lines l;
    Array a(usb, {}, l.say());
    CHECK(!a.tick(0) && usb.writes == 0 && l.said.empty());
    std::puts("PASS no values: nothing sent");
}

// The state file: whole, 0644 whatever the umask, replaced in one step; NotHeld is what is there before the first look.
void stateFile() {
    char dir[] = "/tmp/respeaker-test-XXXXXX";
    CHECK(::mkdtemp(dir));
    const std::string path = std::string(dir) + "/respeaker.json";
    ::umask(077);
    CHECK(writeState(path, NotHeld));
    struct stat st {};
    CHECK(::stat(path.c_str(), &st) == 0 && (st.st_mode & 0777) == 0644);
    const ino_t first = st.st_ino;
    CHECK(writeState(path, R"({"array":"held"})"));
    CHECK(::stat(path.c_str(), &st) == 0 && st.st_ino != first);  // renamed over, never written in place
    char text[64] = {};
    FILE* f = std::fopen(path.c_str(), "r");
    CHECK(f && std::fread(text, 1, sizeof text - 1, f) > 0);
    std::fclose(f);
    CHECK(std::string(text) == "{\"array\":\"held\"}\n");
    CHECK(::access((path + ".next").c_str(), F_OK) != 0);
    CHECK(!writeState(std::string(dir) + "/no-such-folder/respeaker.json", NotHeld));
    ::unlink(path.c_str());
    ::rmdir(dir);
    std::puts("PASS the state file: whole, 0644, renamed over; NotHeld first");
}

// The array found as the kernel lists it: sysfs's files end in a newline (pi4-nuc-5's 1-1.2: "2886\n", "0018\n", busnum
// "1\n", devnum "3\n"); a hub and another device beside it are not it. CONTROL: none there, nothing found.
void foundInSysfs() {
    char dir[] = "/tmp/respeaker-sys-XXXXXX";
    CHECK(::mkdtemp(dir));
    const auto device = [&](const char* name, const char* vendor, const char* product, const char* bus, const char* dev) {
        const std::string d = std::string(dir) + "/" + name;
        CHECK(::mkdir(d.c_str(), 0755) == 0);
        for (const auto& [f, v] : std::map<std::string, std::string>{{"idVendor", vendor}, {"idProduct", product}, {"busnum", bus}, {"devnum", dev}}) {
            FILE* o = std::fopen((d + "/" + f).c_str(), "w");
            CHECK(o);
            std::fprintf(o, "%s\n", v.c_str());
            std::fclose(o);
        }
    };
    device("1-1", "2109", "3431", "1", "2");
    device("1-1.3", "046a", "b103", "1", "4");
    CHECK(linuxUsb(dir)->present().empty());
    device("1-1.2", "2886", "0018", "1", "3");
    CHECK(linuxUsb(dir)->present() == "/dev/bus/usb/001/003");
    CHECK(std::system((std::string("rm -r ") + dir).c_str()) == 0);
    std::puts("PASS found as sysfs lists it (each value with its newline): /dev/bus/usb/001/003; others not it");
}

// A line of the board's file not taken (AGCONOFF=2): the rest is set, but the values never hold, so her core keeps the
// shipped levels while the array's own gain may be on; one Error names the line.
void badLineNeverHolds() {
    Fake usb;
    Lines l;
    const auto c = readConfig("AGCONOFF=2\nAGCGAIN=4\n");
    CHECK(c.values.size() == 1 && c.problems.size() == 1);
    Array a(usb, c.values, l.say(), c.problems);
    for (long t = 0; t < 20000; t += Array::TickMs) CHECK(!a.tick(t));
    const std::vector<uint8_t> gainKept = usb.kept[std::make_pair(uint16_t(19), uint8_t(3))];
    usb.forget();
    CHECK(gainKept != usb.kept[std::make_pair(uint16_t(19), uint8_t(3))] && a.stateJson().find(R"("array":"not held")") != std::string::npos);
    int errors = 0;
    for (const auto& [lvl, line] : l.said)
        if (lvl == Array::Level::Error) {
            errors++;
            CHECK(line.find("line 1") != std::string::npos && line.find("shipped levels") != std::string::npos);
        }
    CHECK(errors == 1);
    std::puts("PASS a line not taken: the rest set, never held, one Error naming it");
}

// A hung array (each transfer would wait its 100 ms): the look ends at the first that fails, held or not; nothing set
// before an answer comes; when answers come back, set and held again.
void hungArray() {
    CHECK(TransferMs <= 100);
    Fake usb;
    Lines l;
    Array a(usb, board(), l.say());
    usb.dead = true;
    for (long t = 0; t < 10000; t += Array::TickMs) {
        const int before = usb.tries;
        CHECK(!a.tick(t) && usb.tries - before <= 1);
    }
    usb.dead = false;
    long t = 70000;
    while (!a.holds()) {
        CHECK((t += Array::TickMs) < 80000);
        a.tick(t);
    }
    usb.dead = true;
    const int before = usb.tries;
    CHECK(!a.tick(t += Array::TickMs) && usb.tries - before == 1 && !a.holds());
    CHECK(a.stateJson().find(R"("array":"not held")") != std::string::npos);
    std::puts("PASS a hung array: one transfer a look at most, not held at once, held again when it answers");
}

// A state that cannot be written: the old file is removed (a stale "held" is worse than none), one line said.
void staleStateRemoved() {
    char dir[] = "/tmp/respeaker-state-XXXXXX";
    CHECK(::mkdtemp(dir));
    const std::string path = std::string(dir) + "/respeaker.json";
    std::vector<std::string> said;
    StateFile f(path, [&](const std::string& s) { said.push_back(s); });
    f.put(R"({"array":"held"})");
    CHECK(::access(path.c_str(), F_OK) == 0 && said.empty());
    CHECK(::mkdir((path + ".next").c_str(), 0755) == 0);  // nothing can be written beside it now
    f.put(NotHeld);
    CHECK(::access(path.c_str(), F_OK) != 0 && said.size() == 1 && said[0].find("removed") != std::string::npos);
    f.put(R"({"array":"gone"})");
    CHECK(said.size() == 1);
    CHECK(::rmdir((path + ".next").c_str()) == 0);
    f.put(NotHeld);
    CHECK(::access(path.c_str(), F_OK) == 0);
    ::unlink(path.c_str());
    ::rmdir(dir);
    std::puts("PASS a state not written: the old one removed, one line; written again when it can be");
}

// The looks on their own thread: the state reaches held, and stop ends it at once (not after its period).
void watchOnItsThread() {
    char dir[] = "/tmp/respeaker-watch-XXXXXX";
    CHECK(::mkdtemp(dir));
    const std::string path = std::string(dir) + "/respeaker.json";
    Fake usb;
    std::vector<std::string> said;
    std::mutex m;
    Array a(usb, board(), [&](Array::Level, const std::string& s) { std::lock_guard<std::mutex> l(m); said.push_back(s); });
    StateFile state(path, [](const std::string&) {});
    state.put(NotHeld);
    Watch w(a, state, 10);
    w.start();
    std::string text;
    for (int i = 0; i < 300 && text.find(R"("array":"held")") == std::string::npos; i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        if (FILE* f = std::fopen(path.c_str(), "r")) {
            char b[256] = {};
            text.assign(b, std::fread(b, 1, sizeof b - 1, f));
            std::fclose(f);
        }
    }
    CHECK(text.find(R"("array":"held")") != std::string::npos);
    w.stop();
    Fake usb2;
    Array a2(usb2, board(), [](Array::Level, const std::string&) {});
    StateFile state2(path + ".2", [](const std::string&) {});
    Watch slow(a2, state2, 60000);
    slow.start();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const auto t = std::chrono::steady_clock::now();
    slow.stop();
    ::unlink((path + ".2").c_str());
    CHECK(std::chrono::steady_clock::now() - t < std::chrono::milliseconds(500));
    ::unlink(path.c_str());
    ::rmdir(dir);
    std::puts("PASS the looks on their own thread: held in the state file; stopped at once");
}

// Where the array hears a voice: asked only while it hears one (one transfer, else two), kept with its time, given for the
// question's own time; none outside it, none while nobody speaks, none that is no angle.
void directionsHeard() {
    CHECK(readValue(VoiceActivity) == 0xE0 && VoiceActivity.id == 19 && readValue(DoaAngle) == 0xC0 && DoaAngle.id == 21);
    Fake usb;
    Directions d(usb);
    usb.keep(DoaAngle, 77);  // the last voice's, still there
    usb.keep(VoiceActivity, 0);
    CHECK(d.look(1000) && usb.reads == 1 && d.between(0, 5000).empty());
    usb.keep(VoiceActivity, 1);
    usb.keep(DoaAngle, 320);
    CHECK(d.look(1250) && usb.reads == 3);
    usb.keep(DoaAngle, 359);
    CHECK(d.look(1500));
    usb.keep(DoaAngle, 0);
    CHECK(d.look(1750));
    usb.keep(DoaAngle, 400);
    CHECK(d.look(2000));
    const auto r = d.between(1250, 1750);
    CHECK(r.size() == 3 && r[0].at == 1250 && r[0].degrees == 320 && r[1].degrees == 359 && r[2].degrees == 0);
    CHECK(d.between(1251, 1749).size() == 1 && d.between(1800, 9000).empty() && d.between(0, 1249).empty() && usb.writes == 0);
    std::puts("PASS where a voice comes from: asked only while there is one, given for the question's time, nothing written");
}

// Kept for seconds only; a long turn's answer is as many as the message takes, over all of it.
void directionsForSeconds() {
    Fake usb;
    Directions d(usb);
    usb.keep(VoiceActivity, 1);
    uint64_t t = 1000;
    for (int i = 0; i < 400; i++, t += Directions::EveryMs) {
        usb.keep(DoaAngle, i % 360);
        CHECK(d.look(t));
    }
    const uint64_t last = t - Directions::EveryMs;
    const auto r = d.between(0, t);
    CHECK(r.size() == Directions::Most && r.back().at == last && r.front().at == last - Directions::KeepMs);
    for (size_t i = 1; i < r.size(); i++) CHECK(r[i].at > r[i - 1].at && r[i].at - r[i - 1].at <= 4 * Directions::EveryMs);
    CHECK(d.between(last - 1000, last).size() == 5);
    std::puts("PASS kept for 30 s; a long turn: 32 readings over all of it");
}

// An array that does not answer, or is gone: one transfer, nothing kept.
void directionsUnanswered() {
    Fake usb;
    Directions d(usb);
    usb.keep(VoiceActivity, 1);
    usb.dead = true;
    CHECK(!d.look(1000) && usb.tries == 1);
    usb.dead = false;
    usb.at = "";
    CHECK(!d.look(1250) && d.between(0, 5000).empty());
    std::puts("PASS no answer: one transfer, no reading");
}

// On the looks' own thread: at most one look each period, the array's values looked at as before; no array: nothing is
// asked; directions not wanted: no transfer more than before.
void directionsOnTheWatch() {
    const auto run = [](Fake& usb, Directions* d, std::vector<std::string>* said) {
        char dir[] = "/tmp/respeaker-dir-XXXXXX";
        CHECK(::mkdtemp(dir));
        const std::string path = std::string(dir) + "/respeaker.json";
        std::mutex m;
        Array a(usb, board(), [&](Array::Level, const std::string& s) { std::lock_guard<std::mutex> l(m); if (said) said->push_back(s); });
        StateFile state(path, [](const std::string&) {});
        {
            Watch w(a, state, 200, d);
            w.start();
            std::this_thread::sleep_for(std::chrono::milliseconds(700));
            w.stop();
        }
        std::string text;
        if (FILE* f = std::fopen(path.c_str(), "r")) {
            char b[256] = {};
            text.assign(b, std::fread(b, 1, sizeof b - 1, f));
            std::fclose(f);
        }
        ::unlink(path.c_str());
        ::rmdir(dir);
        return text;
    };
    Fake usb;
    usb.keep(VoiceActivity, 1);
    usb.keep(DoaAngle, 321);
    Directions d(usb, 50);
    std::vector<std::string> said;
    const auto text = run(usb, &d, &said);
    const auto r = d.between(0, ~uint64_t(0));
    CHECK(r.size() >= 3 && r.size() <= 15 && r[0].degrees == 321);
    for (size_t i = 1; i < r.size(); i++) CHECK(r[i].at - r[i - 1].at >= 49);
    const auto now = uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
    CHECK(r.back().at <= now && r.back().at + 5000 > now);  // the clock her core's question is in
    CHECK(text.find(R"("array":"held")") != std::string::npos && text.find("321") == std::string::npos);
    for (const auto& s : said) CHECK(s.find("321") == std::string::npos);
    Fake none;
    none.at = "";
    Directions d2(none, 10);
    run(none, &d2, nullptr);
    CHECK(none.reads == 0 && none.tries == 0 && d2.between(0, ~uint64_t(0)).empty());
    Fake plain;
    plain.keep(VoiceActivity, 1);
    run(plain, nullptr, nullptr);
    CHECK(plain.reads <= 4 * 2);  // the board's two values at each look, no more
    std::puts("PASS on the looks' own thread, at its pace; in no state file and no line; no array: nothing asked; not wanted: nothing more");
}

int main() {
    encoding();
    config();
    setOnce();
    lostInPlace();
    notHeld();
    errorsOnceAMinute();
    absentAndReplug();
    nothingToSet();
    stateFile();
    foundInSysfs();
    badLineNeverHolds();
    hungArray();
    staleStateRemoved();
    watchOnItsThread();
    directionsHeard();
    directionsForSeconds();
    directionsUnanswered();
    directionsOnTheWatch();
}
