// cabin-sensor-player: a board that is not there. Two pseudo-terminals in DIR, `commands` and `data`; the first takes the
// configuration as the demo does, and once the sensor is started the second sends made-up frames, five a second.
//
//   cabin-sensor-player --places FILE --dir DIR [--now] [--mid] [--cut] [SCENE ...]
//
//   empty:SECONDS  person:PLACE:SECONDS  still:PLACE:SECONDS   still: seen in three frames every four seconds
//   silent:SECONDS no frame                broken:SECONDS        frames cut, or with a length that lies
//
// The scenes run in turn, then the program ends; with none, each place has a person for a while, for ever. --now: begins
// without waiting for the configuration.
// --mid: the first bytes are the second half of a frame, as for a reader that comes in the middle of one. --cut: the last are the
// first half of one, as when the board is pulled out.
#include "MadeUp.h"
#include "Settings.h"

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <random>
#include <sstream>
#include <string>

#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>

using namespace cabin_sensor;
using Clock = std::chrono::steady_clock;

namespace {

volatile std::sig_atomic_t stop = 0;

struct Scene {
    std::string what;
    int place = 0;
    double seconds = 0;
};

// The commands of the xWR18xx demo and how many arguments each takes: {the fewest, the most}.
const std::map<std::string, std::pair<int, int>> Commands{
    {"sensorStop", {0, 0}}, {"flushCfg", {0, 0}}, {"dfeDataOutputMode", {1, 1}}, {"channelCfg", {3, 3}}, {"adcCfg", {2, 2}},
    {"adcbufCfg", {5, 5}}, {"profileCfg", {14, 14}}, {"chirpCfg", {8, 8}}, {"frameCfg", {7, 7}}, {"lowPower", {2, 2}},
    {"guiMonitor", {7, 7}}, {"cfarCfg", {9, 9}}, {"multiObjBeamForming", {3, 3}}, {"clutterRemoval", {2, 2}},
    {"calibDcRangeSig", {5, 5}}, {"extendedMaxVelocity", {2, 2}}, {"lvdsStreamCfg", {4, 4}},
    {"compRangeBiasAndRxChanPhase", {25, 25}}, {"measureRangeBiasAndRxChanPhase", {3, 3}}, {"CQRxSatMonitor", {5, 5}},
    {"CQSigImgMonitor", {3, 3}}, {"analogMonitor", {2, 2}}, {"aoaFovCfg", {5, 5}}, {"cfarFovCfg", {4, 4}}, {"calibData", {3, 3}},
    {"sensorStart", {0, 1}}};

struct Board {
    std::map<std::string, int> had;
    bool started = false;

    std::string answer(const std::string& line) {
        std::istringstream in(line);
        std::string command, argument;
        int arguments = 0;
        in >> command;
        while (in >> argument) ++arguments;
        if (command.empty()) return "";
        const auto known = Commands.find(command);
        if (known == Commands.end()) return "'" + command + "' is not recognized as a CLI command\n";
        if (arguments < known->second.first || arguments > known->second.second) return "Error: wrong number of arguments\nError -1\n";
        if (command == "sensorStop") started = false;
        if (command == "flushCfg") had.clear();
        if (command == "sensorStart") {
            for (const auto& each : Commands)
                if (each.first != "sensorStart" && each.first != "sensorStop" && each.first != "flushCfg" && !had.count(each.first))
                    return "Error: not without " + each.first + "\nError -1\n";
            started = true;
        }
        ++had[command];
        return "Done\n";
    }
};

// Raw, and its other end kept open, so that whoever reads may come and go.
int terminal(const std::string& link) {
    const int fd = posix_openpt(O_RDWR | O_NOCTTY | O_CLOEXEC);
    if (fd < 0 || grantpt(fd) || unlockpt(fd)) return -1;
    const char* const name = ptsname(fd);
    const int other = name ? open(name, O_RDWR | O_NOCTTY | O_CLOEXEC) : -1;
    termios t{};
    if (other < 0 || tcgetattr(other, &t)) return -1;
    cfmakeraw(&t);
    if (tcsetattr(other, TCSANOW, &t) || fcntl(fd, F_SETFL, O_NONBLOCK)) return -1;
    char old[4096];
    if (readlink(link.c_str(), old, sizeof old) > 0) unlink(link.c_str());  // an earlier player's; a real file stays
    return symlink(name, link.c_str()) ? -1 : fd;
}

int usage() {
    std::fputs("usage: cabin-sensor-player --places FILE --dir DIR [--now] [--mid] [--cut] [empty:S | silent:S | broken:S | person:PLACE:S | still:PLACE:S ...]\n", stderr);
    return 2;
}

}  // namespace

int main(int argc, char** argv) {
    std::string places_file, dir;
    bool now = false, mid = false, cut = false;
    std::vector<Scene> scenes;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--places" && i + 1 < argc) places_file = argv[++i];
        else if (a == "--dir" && i + 1 < argc) dir = argv[++i];
        else if (a == "--now") now = true;
        else if (a == "--mid") mid = true;
        else if (a == "--cut") cut = true;
        else {
            Scene s;
            std::istringstream in(a);
            std::getline(in, s.what, ':');
            const bool placed = s.what == "person" || s.what == "still";
            char colon = 0;
            if (!placed && s.what != "empty" && s.what != "silent" && s.what != "broken") return usage();
            if (placed && !(in >> s.place >> colon && colon == ':')) return usage();
            if (!(in >> s.seconds) || s.seconds <= 0 || !in.eof()) return usage();
            scenes.push_back(s);
        }
    }
    Settings settings;
    std::string error;
    std::ifstream file(places_file);
    if (dir.empty() || !file) return usage();
    if (!read_settings(file, settings, error)) {
        std::fprintf(stderr, "%s: %s\n", places_file.c_str(), error.c_str());
        return 2;
    }
    const bool for_ever = scenes.empty();
    if (for_ever)
        for (const Box& b : settings.places) {
            scenes.push_back({"empty", 0, 5});
            scenes.push_back({"person", b.number, 15});
            scenes.push_back({"still", b.number, 15});
        }
    std::map<int, Box> boxes;
    for (const Box& b : settings.places) boxes[b.number] = b;
    for (const Scene& s : scenes)
        if (s.place && !boxes.count(s.place)) {
            std::fprintf(stderr, "no place %d\n", s.place);
            return 2;
        }

    std::signal(SIGINT, [](int) { stop = 1; });
    std::signal(SIGTERM, [](int) { stop = 1; });
    const int commands = terminal(dir + "/commands"), data = terminal(dir + "/data");
    if (commands < 0 || data < 0) {
        std::perror(dir.c_str());
        return 1;
    }
    std::printf("commands %s/commands\ndata %s/data\n", dir.c_str(), dir.c_str());
    std::fflush(stdout);

    std::mt19937 random(1);
    const auto some = [&](double low, double high) { return static_cast<float>(std::uniform_real_distribution<>(low, high)(random)); };
    const auto person = [&](const Box& b, int count, double speed) {
        std::vector<Point> out;
        for (int i = 0; i < count; ++i) {
            const auto within = [&](double low, double high) { return some(low + 0.3 * (high - low), high - 0.3 * (high - low)); };
            out.push_back({within(b.x0, b.x1), within(b.y0, b.y1), within(b.z0, b.z1), some(-speed, speed), some(16, 30)});
        }
        return out;
    };

    Board board;
    board.started = now;
    std::string typed;
    std::size_t scene = 0;
    std::uint32_t number = 0;
    int of_scene = 0;
    constexpr auto Pace = std::chrono::milliseconds(200);
    auto next = Clock::now();
    auto scene_end = next;
    bool running = false;
    while (!stop) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(next - Clock::now()).count();
        pollfd p{commands, POLLIN, 0};
        if (poll(&p, 1, left > 0 ? static_cast<int>(left) : 0) > 0 && (p.revents & POLLIN)) {
            char c[256];
            const ssize_t n = read(commands, c, sizeof c);
            for (ssize_t i = 0; i < n; ++i) {
                if (c[i] != '\n') {
                    typed += c[i];
                    continue;
                }
                const std::string out = typed + "\n" + board.answer(typed) + "\nmmwDemo:/>";  // with its echo
                typed.clear();
                if (write(commands, out.data(), out.size()) < 0) std::perror("commands");
            }
        }
        if (Clock::now() < next) continue;
        next += Pace;
        if (!board.started) continue;
        if (!running) {
            running = true;
            if (mid) {
                const made_up::Bytes whole = made_up::frame(0, {});
                if (write(data, whole.data() + whole.size() / 2, whole.size() - whole.size() / 2) < 0) std::perror("data");
            }
            scene_end = Clock::now() + std::chrono::milliseconds(static_cast<long>(scenes[0].seconds * 1000));
        }
        if (Clock::now() >= scene_end) {
            of_scene = 0;
            if (++scene == scenes.size()) {
                if (!for_ever) break;
                scene = 0;
            }
            scene_end += std::chrono::milliseconds(static_cast<long>(scenes[scene].seconds * 1000));
        }
        const Scene& s = scenes[scene];
        ++number;
        const int turn = of_scene++;
        if (s.what == "silent") continue;
        std::vector<Point> points;
        if (s.what == "person") points = person(boxes[s.place], 8, 0.6);
        if (s.what == "still" && turn % 20 < 3) points = person(boxes[s.place], 2, 0.08);
        if (turn % 7 == 0) points.push_back({some(-3, 3), some(4, 5), some(-1, 1), some(-1, 1), some(12, 14)});  // a stray one outside
        made_up::Bytes bytes = made_up::frame(number, points);
        if (s.what == "broken") {
            if (turn % 2) bytes.resize(bytes.size() / 2);
            else made_up::set(bytes, 12, 12345 * 32);
        }
        // In pieces, as a port hands them on. Nobody reads: the rest is lost, as on a wire.
        for (std::size_t at = 0; at < bytes.size();) {
            const ssize_t n = write(data, bytes.data() + at, std::min<std::size_t>(64, bytes.size() - at));
            if (n <= 0) break;
            at += static_cast<std::size_t>(n);
        }
    }
    if (cut) {
        const made_up::Bytes whole = made_up::frame(++number, person(settings.places.front(), 8, 0.6));
        if (write(data, whole.data(), whole.size() / 2) < 0) std::perror("data");
        usleep(500000);  // read before the port goes: what is not read then is lost with it
    }
    unlink((dir + "/commands").c_str());
    unlink((dir + "/data").c_str());
    return 0;
}
