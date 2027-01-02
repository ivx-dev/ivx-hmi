// cabin-sensor-read: reads the board's data port (or the player's) and prints who is where, a line for each change (People.h).
//
//   cabin-sensor-read --places config/places.conf --data PORT [--commands PORT --config config/cabin.cfg]
//                     [--every SECONDS] [--for SECONDS] [--frames]
//
// The lines are all that it says about people. --frames says on stderr how many frames came, for trying a board.
#include "Port.h"
#include "Radar.h"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <thread>

using namespace cabin_sensor;

namespace {
volatile std::sig_atomic_t stop = 0;

int usage() {
    std::fputs("usage: cabin-sensor-read --places FILE --data PORT [--commands PORT --config FILE]\n"
               "                         [--every SECONDS] [--for SECONDS] [--frames]\n", stderr);
    return 2;
}
}  // namespace

int main(int argc, char** argv) {
    std::map<std::string, std::string> given;
    bool frames = false;
    for (int i = 1; i < argc; ++i) {
        const std::string name = argv[i];
        if (name == "--frames") frames = true;
        else if ((name == "--places" || name == "--data" || name == "--commands" || name == "--config" || name == "--every" ||
                  name == "--for") && i + 1 < argc) given[name] = argv[++i];
        else return usage();
    }
    if (!given.count("--places") || !given.count("--data") || given.count("--commands") != given.count("--config")) return usage();
    const double every = given.count("--every") ? std::atof(given["--every"].c_str()) : 0;
    const double length = given.count("--for") ? std::atof(given["--for"].c_str()) : 0;

    Settings settings;
    std::string error;
    std::ifstream places(given["--places"]);
    if (!places || !read_settings(places, settings, error)) {
        std::fprintf(stderr, "%s: %s\n", given["--places"].c_str(), places.is_open() ? error.c_str() : "cannot be opened");
        return 2;
    }
    std::signal(SIGINT, [](int) { stop = 1; });
    std::signal(SIGTERM, [](int) { stop = 1; });

    Radar radar(settings);
    Port data;
    People said;
    bool first = true;
    const Time begun = Clock::now();
    Time last_line = begun, last_try = begun - std::chrono::hours(1), last_count = begun, good = begun;  // good: connected, or well
    std::string complaint;  // said once, not every second
    const auto complain = [&](const std::string& what) {
        if (what != complaint && !what.empty()) std::fprintf(stderr, "%s\n", what.c_str());
        complaint = what;
    };

    // The port opened, and the board configured where asked. A board that lost its power has to be told everything again.
    const auto connect = [&] {
        if (!data.open(given["--data"], Port::Speed::Data)) return complain(given["--data"] + ": " + std::strerror(errno));
        radar.reopened();
        if (given.count("--commands")) {
            Port commands;
            std::ifstream file(given["--config"]);
            std::string why;
            if (!file) why = given["--config"] + ": cannot be opened";
            else if (!commands.open(given["--commands"], Port::Speed::Commands)) why = given["--commands"] + ": " + std::strerror(errno);
            else if (!configure(commands, file, error)) why = "not configured: " + error;
            if (!why.empty()) {
                data.close();
                return complain(why);
            }
        }
        complain("");
        good = Clock::now();
    };

    while (!stop) {
        Time now = Clock::now();
        if (length > 0 && Seconds(now - begun).count() >= length) break;
        std::uint8_t part[4096];
        std::ptrdiff_t n = 0;
        if (data.is_open()) {
            n = data.read(part, sizeof part, std::chrono::milliseconds(100));
            if (n < 0) complain(given["--data"] + ": gone");
        } else if (Seconds(now - last_try).count() >= 2) {
            connect();
            last_try = Clock::now();
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        now = Clock::now();
        if (n > 0) radar.bytes(part, static_cast<std::size_t>(n), now);
        const People people = radar.people(now);
        if (people.well) good = now;
        // Silent for long: perhaps the board lost its power and its USB side did not. It is told everything again.
        if (data.is_open() && given.count("--commands") && Seconds(now - good).count() >= 10) data.close();
        if (first || differs(people, said) || (every > 0 && Seconds(now - last_line).count() >= every)) {
            std::printf("%s\n", line(people, now).c_str());
            std::fflush(stdout);
            said = people;
            first = false;
            last_line = now;
        }
        if (frames && Seconds(now - last_count).count() >= 5) {
            std::fprintf(stderr, "frames=%llu broken=%llu\n", static_cast<unsigned long long>(radar.frames()),
                         static_cast<unsigned long long>(radar.broken()));
            last_count = now;
        }
    }
    return 0;
}
