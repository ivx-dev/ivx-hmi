// A call's mute (CallMute.h): which nodes carry the call's microphone, and what each is set to. No PipeWire behind it.
#include "CallMute.h"

#include <cstdio>
#include <cstdlib>
#include <map>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

using namespace ivx::audio;
using Kind = CallMicrophones::Kind;

// What the graph holds after the sets are done, node by node.
struct Graph {
    std::map<uint32_t, bool> mute;
    void apply(const CallMicrophones::Sets& sets) {
        for (const auto& [id, on] : sets) mute[id] = on;
    }
};

void kinds() {
    CHECK(CallMicrophones::kind("ivx.call.source", "Audio/Source/Internal", "") == Kind::Canceller);
    CHECK(CallMicrophones::kind("bluez_output.00_00_5E_00_53_01.1", "Stream/Input/Audio", "Communication") == Kind::Stream);
    CHECK(CallMicrophones::kind("projection.mic", "Stream/Input/Audio", "Call") == Kind::Stream);
    CHECK(CallMicrophones::kind("ivx.call.capture", "Stream/Input/Audio", "Loopback") == Kind::None);  // the canceller's own
    CHECK(CallMicrophones::kind("nina.recorder", "Stream/Input/Audio", "Communication") == Kind::None);  // her microphone is no call
    CHECK(CallMicrophones::kind("bluez_input.00_00_5E_00_53_01.1", "Stream/Output/Audio", "Communication") == Kind::None);  // the phone's voice
    CHECK(CallMicrophones::kind("projection.music", "Stream/Output/Audio", "Call") == Kind::None);  // a playback, not a recording
    std::puts("PASS the call's microphone: the canceller's source by name, a phone's recording stream, a part's Call capture; nothing else");
}

void cancellerFirst() {
    CallMicrophones m;
    Graph g;
    g.apply(m.appeared(1, Kind::Canceller));
    g.apply(m.appeared(2, Kind::Stream));
    CHECK(!g.mute[1] && !g.mute[2]);  // at the start: heard
    g.apply(m.want(true));
    CHECK(g.mute[1] && !g.mute[2]);   // the canceller's source, and only it
    CHECK(m.muted());
    g.apply(m.want(true));            // asked again: the same
    CHECK(g.mute[1] && !g.mute[2]);
    g.apply(m.want(false));
    CHECK(!g.mute[1] && !g.mute[2]);
    CHECK(!m.muted());
    std::puts("PASS with the canceller there, its source carries the mute; asked twice, the same; off, all heard");
}

void noCanceller() {
    CallMicrophones m;
    Graph g;
    g.apply(m.appeared(2, Kind::Stream));
    g.apply(m.want(true));
    CHECK(g.mute[2]);
    g.apply(m.appeared(3, Kind::Stream));  // a stream that comes while muted
    CHECK(g.mute[3]);
    g.apply(m.appeared(4, Kind::None));
    CHECK(!g.mute.count(4));
    g.apply(m.want(false));
    CHECK(!g.mute[2] && !g.mute[3]);
    std::puts("PASS without the canceller, the call's recording streams carry the mute, also one that comes later");
}

void wireplumberRestarts() {
    CallMicrophones m;
    Graph g;
    g.apply(m.appeared(1, Kind::Canceller));
    g.apply(m.appeared(2, Kind::Stream));
    g.apply(m.want(true));
    g.apply(m.gone(1));                    // WirePlumber goes, and its canceller with it
    CHECK(g.mute[2]);                      // the stream carries the mute meanwhile
    g.apply(m.appeared(7, Kind::Canceller));  // a new node, a new id
    CHECK(g.mute[7] && !g.mute[2]);        // set again on the new one; the stream is heard through it
    g.apply(m.gone(2));
    CHECK(g.mute[7]);
    g.apply(m.want(false));
    CHECK(!g.mute[7]);
    std::puts("PASS WirePlumber restarted during a muted call: the mute is set again on its new canceller");
}

void graphGone() {
    CallMicrophones m;
    Graph g;
    g.apply(m.appeared(1, Kind::Canceller));
    g.apply(m.want(true));
    m.clear();                              // the daemon is away
    CHECK(m.muted());
    g.apply(m.appeared(9, Kind::Canceller));
    CHECK(g.mute[9]);
    CHECK(m.gone(42).empty());
    std::puts("PASS the graph gone and back: the mute wanted is kept and set on what comes");
}

int main() {
    kinds();
    cancellerFirst();
    noCanceller();
    wireplumberRestarts();
    graphGone();
}
