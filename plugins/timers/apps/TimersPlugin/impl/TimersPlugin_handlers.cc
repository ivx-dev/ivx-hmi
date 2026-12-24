// The stand-in for Nina's node, for the tests: the timers of IVX_TIMERS_STANDIN's file, told when it changes. A line is
// a timer: its number, when it rings (Unix s; 0: it has no time now), what for, how it comes back, with | between.
#include "lib/TimersPlugin.hh"

#include "model.h"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string_view>
#include <thread>

namespace system_nina_timers {
namespace {

namespace rt = ::theia::runtime;
using State = TimersPluginState;

template <size_t N> void put(char (&to)[N], std::string_view from) { to[from.copy(to, N - 1)] = '\0'; }

TimersState now(const State& s) {
    TimersState m{};
    m.has_stamp = true;
    put(m.stamp.start, s.start);
    m.stamp.revision = s.revision;
    std::istringstream lines(s.text);
    for (std::string line; std::getline(lines, line);) {
        if (m.timers_count == std::size(m.timers)) {
            ++m.more;
            continue;
        }
        auto& t = m.timers[m.timers_count++];
        std::istringstream fields(line);
        std::string number, at, what, back;
        std::getline(std::getline(std::getline(std::getline(fields, number, '|'), at, '|'), what, '|'), back, '|');
        t.number = uint32_t(std::strtoul(number.c_str(), nullptr, 10));
        t.at = std::strtoull(at.c_str(), nullptr, 10);
        put(t.what, what);
        put(t.comes_back, back);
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

void TimersPlugin::init(State& s) {
    s.start = ivx::plugin::newStart();
    if (const char* file = std::getenv("IVX_TIMERS_STANDIN")) s.file = file;
    look(s);
    pg_watch<TimersState>([this] { rt::post_info(*this, "listeners"); });
    s.core = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Core,
                                                   ivx::plugin::Identity{tipc_instance(), "timers", s.start, "0.1.0", ivx::plugin::Model});
    s.clock = std::thread([this] {
        for (; !stopping(); std::this_thread::sleep_for(std::chrono::milliseconds(100))) rt::post_info(*this, "look");
    });
    s.clock.detach();  // the process ends with the supervisor's signal, and with it this
}

void TimersPlugin::handle_info(const char* info, State& s) {
    if (std::string_view(info) == "look") {
        if (!look(s)) return;
        ++s.revision;
    }
    broadcast_events_timers_state(now(s));
}

TimersState TimersPlugin::handle_call(const TimersNow&, State& s) { return now(s); }

}  // namespace system_nina_timers
