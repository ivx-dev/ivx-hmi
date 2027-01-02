// The stand-in for Nina's node, for the tests: so many steps as IVX_NARRATION_STANDIN's file says, told when it says
// more. As hers: twelve in a page, the newest first; her log's numbers have gaps and go on after a new start.
#include "lib/NarrationPlugin.hh"

#include "model.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string_view>
#include <thread>

namespace system_nina_narration {
namespace {

namespace rt = ::theia::runtime;
using State = NarrationPluginState;
constexpr int Gap = 10;  // the n-th step has the number n * Gap

template <size_t N> void put(char (&to)[N], std::string_view from) { to[from.copy(to, N - 1)] = '\0'; }

void fill(system_nina_narration_NarrationStep& to, int n) {
    to.number = uint64_t(n) * Gap;
    to.at = 1798000000 + uint64_t(n) * 60;
    static constexpr NarrationEnd Ends[] = {NARRATION_NOTED, NARRATION_DONE, NARRATION_SENT, NARRATION_ASKS, NARRATION_LEFT, NARRATION_FAILED, NARRATION_END_UNKNOWN};
    to.end = Ends[n % 7];
    if (to.end == NARRATION_END_UNKNOWN) put(to.end_why, "of a later Nina");
    if (to.end != NARRATION_NOTED) put(to.who, "owner");
    put(to.what, "Web Radio: radio play (number " + std::to_string(n) + ")");
    static constexpr std::string_view Deeds[] = {"Navigation: go", "Navigation: stop", "Radio: play", "Climate: set (celsius 22, zone driver)"};
    if (n >= 100) put(to.what, Deeds[n % 4]);  // in the words that hers have (nina-car core/carcore/narration)
    if (n % 7 == 5) return;  // no rule of hers
    to.why_count = 1;
    put(to.why[0].says, "Nobody asked me to begin a music: what was said was a question. I answer it and change nothing.");
    put(to.why[0].rule, "leave[D=begin,K=music]");
    if (n % 7 != 4) return;
    to.why_count = 2;
    put(to.why[1].rule, "judge warden");  // a rule without a sentence
    to.more = 3;
}

// Those before the number; 0: the newest.
NarrationState page(const State& s, uint64_t before) {
    NarrationState m{};
    m.has_stamp = true;
    put(m.stamp.start, s.start);
    m.stamp.revision = s.revision;
    int n = s.steps;
    if (before) n = std::min(n, int((before - 1) / Gap));
    for (; n > 0 && m.steps_count < std::size(m.steps); --n) fill(m.steps[m.steps_count++], n);
    if (n > 0) m.earlier = uint64_t(n + 1) * Gap;
    return m;
}

void look(State& s) {
    std::ifstream in(s.file);
    if (int n = 0; in >> n) s.steps = n;
}

}  // namespace

void NarrationPlugin::init(State& s) {
    s.start = ivx::plugin::newStart();
    if (const char* file = std::getenv("IVX_NARRATION_STANDIN")) s.file = file;
    look(s);
    pg_watch<NarrationState>([this] { rt::post_info(*this, "listeners"); });
    s.core = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Core,
                                                   ivx::plugin::Identity{tipc_instance(), "narration", s.start, "0.1.2", ivx::plugin::Model});
    s.clock = std::thread([this] {
        for (; !stopping(); std::this_thread::sleep_for(std::chrono::milliseconds(100))) rt::post_info(*this, "look");
    });
    s.clock.detach();  // the process ends with the supervisor's signal, and with it this
}

void NarrationPlugin::handle_info(const char* info, State& s) {
    if (std::string_view(info) == "look") {
        const int had = s.steps;
        look(s);
        if (s.steps == had) return;
        ++s.revision;
    }
    broadcast_events_narration_state(page(s, 0));
}

NarrationState NarrationPlugin::handle_call(const NarrationNow&, State& s) { return page(s, 0); }
NarrationState NarrationPlugin::handle_call(const NarrationBefore& m, State& s) { return page(s, m.number); }

}  // namespace system_nina_narration
