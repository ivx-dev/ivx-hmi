// The stand-in for Nina's node, for the tests: what IVX_AGENDA_STANDIN's file has, told when it changes. Its first line is the
// account's number; each after it is one that is coming: its kind's number, when (Unix s; 0: no time), its end, 1 if it is
// all day, what it is, with | between.
#include "lib/AgendaPlugin.hh"

#include "model.h"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string_view>
#include <thread>

namespace system_nina_agenda {
namespace {

namespace rt = ::theia::runtime;
using State = AgendaPluginState;

template <size_t N> void put(char (&to)[N], std::string_view from) { to[from.copy(to, N - 1)] = '\0'; }

AgendaState now(const State& s) {
    AgendaState m{};
    m.has_stamp = true;
    put(m.stamp.start, s.start);
    m.stamp.revision = s.revision;
    std::istringstream lines(s.text);
    std::string line;
    if (std::getline(lines, line)) m.account = AgendaAccount(std::atoi(line.c_str()));
    while (std::getline(lines, line)) {
        if (m.coming_count == std::size(m.coming)) {
            ++m.more;
            continue;
        }
        auto& c = m.coming[m.coming_count++];
        std::istringstream fields(line);
        std::string field[5];
        for (auto& f : field) std::getline(fields, f, '|');
        c.kind = AgendaKind(std::atoi(field[0].c_str()));
        c.at = std::strtoull(field[1].c_str(), nullptr, 10);
        c.end = std::strtoull(field[2].c_str(), nullptr, 10);
        c.all_day = field[3] == "1";
        put(c.what, field[4]);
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

void AgendaPlugin::init(State& s) {
    s.start = ivx::plugin::newStart();
    if (const char* file = std::getenv("IVX_AGENDA_STANDIN")) s.file = file;
    look(s);
    pg_watch<AgendaState>([this] { rt::post_info(*this, "listeners"); });
    s.core = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Core,
                                                   ivx::plugin::Identity{tipc_instance(), "agenda", s.start, "0.1.0", ivx::plugin::Model});
    s.clock = std::thread([this] {
        for (; !stopping(); std::this_thread::sleep_for(std::chrono::milliseconds(100))) rt::post_info(*this, "look");
    });
    s.clock.detach();  // the process ends with the supervisor's signal, and with it this
}

void AgendaPlugin::handle_info(const char* info, State& s) {
    if (std::string_view(info) == "look") {
        if (!look(s)) return;
        ++s.revision;
    }
    broadcast_events_agenda_state(now(s));
}

AgendaState AgendaPlugin::handle_call(const AgendaNow&, State& s) { return now(s); }

}  // namespace system_nina_agenda
