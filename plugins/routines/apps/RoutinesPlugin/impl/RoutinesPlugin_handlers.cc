// The stand-in for Nina's node, for the tests: the routines of IVX_ROUTINES_STANDIN's file, told when it changes. A line is
// a routine: its id, its name, when, what it does, on or off, when it last ran (Unix s; 0: never), with | between. A press is
// done on the file, as hers is on what she keeps; one whose name begins with "Hers" is refused, with a sentence.
#include "lib/RoutinesPlugin.hh"

#include "model.h"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string_view>
#include <thread>
#include <vector>

namespace system_nina_routines {
namespace {

namespace rt = ::theia::runtime;
using State = RoutinesPluginState;

template <size_t N> void put(char (&to)[N], std::string_view from) { to[from.copy(to, N - 1)] = '\0'; }

std::vector<std::string> fields(const std::string& line) {
    std::vector<std::string> out;
    std::istringstream in(line);
    for (std::string f; std::getline(in, f, '|');) out.push_back(f);
    out.resize(6);
    return out;
}

RoutinesState now(const State& s) {
    RoutinesState m{};
    m.has_stamp = true;
    put(m.stamp.start, s.start);
    m.stamp.revision = s.revision;
    std::istringstream lines(s.text);
    for (std::string line; std::getline(lines, line);) {
        if (m.routines_count == std::size(m.routines)) {
            ++m.more;
            continue;
        }
        auto& r = m.routines[m.routines_count++];
        const auto f = fields(line);
        put(r.id, f[0]);
        put(r.name, f[1]);
        put(r.when, f[2]);
        put(r.what, f[3]);
        r.on = f[4] == "on";
        r.last = std::strtoull(f[5].c_str(), nullptr, 10);
    }
    return m;
}

bool look(State& s) {
    std::ostringstream all;
    if (std::ifstream in(s.file); in) all << in.rdbuf();
    if (all.str() == s.text) return false;
    s.text = all.str();
    return true;
}

}  // namespace

void RoutinesPlugin::init(State& s) {
    s.start = ivx::plugin::newStart();
    if (const char* file = std::getenv("IVX_ROUTINES_STANDIN")) s.file = file;
    look(s);
    pg_watch<RoutinesState>([this] { rt::post_info(*this, "listeners"); });
    s.core = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Core,
                                                   ivx::plugin::Identity{tipc_instance(), "routines", s.start, "0.1.1", ivx::plugin::Model});
    s.clock = std::thread([this] {
        for (; !stopping(); std::this_thread::sleep_for(std::chrono::milliseconds(100))) rt::post_info(*this, "look");
    });
    s.clock.detach();  // the process ends with the supervisor's signal, and with it this
}

void RoutinesPlugin::handle_info(const char* info, State& s) {
    if (std::string_view(info) == "look") {
        if (!look(s)) return;
        ++s.revision;
    }
    broadcast_events_routines_state(now(s));
}

RoutinesState RoutinesPlugin::handle_call(const RoutinesNow&, State& s) { return now(s); }

RoutineAnswer RoutinesPlugin::handle_call(const RoutinePressed& m, State& s) {
    RoutineAnswer a{};
    std::string text;
    std::istringstream lines(s.text);
    for (std::string line; std::getline(lines, line);) {
        auto f = fields(line);
        if (f[0] == m.id && f[1].rfind("Hers", 0) == 0) {
            put(a.why, "I have no such routine to turn off.");
        } else if (f[0] == m.id) {
            a.done = true;
            if (m.press == ROUTINE_FORGET) continue;
            f[4] = m.press == ROUTINE_ON ? "on" : "off";
            line = f[0] + "|" + f[1] + "|" + f[2] + "|" + f[3] + "|" + f[4] + "|" + f[5];
        }
        text += line + "\n";
    }
    if (a.done) std::ofstream(s.file) << text;  // the clock's look tells it
    return a;
}

}  // namespace system_nina_routines
