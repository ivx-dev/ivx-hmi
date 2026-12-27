// A call's mute (CallMute.h): which nodes carry the call's microphone, and what each is set to. No PipeWire behind it.
#include "Backoff.h"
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

void bornMuted() {
    CallMicrophones m;
    Graph g;
    CHECK(m.muted() && !m.any());               // born muted: until a Call turn is granted
    g.apply(m.appeared(1, 101));                 // the canceller's source, not marked yet
    g.apply(m.appeared(2, 102));                 // a phone's stream
    CHECK(g.mute.empty() && m.any() && !m.marked(1));  // left alone until the hook has muted and marked it
    g.apply(m.mark(101));
    CHECK(g.mute.size() == 1 && g.mute[1] && m.marked(1));
    g.apply(m.mark(102));
    CHECK(g.mute[2]);
    g.apply(m.want(false));                       // a Call turn granted: heard, every marked node
    CHECK(!g.mute[1] && !g.mute[2]);
    g.apply(m.want(true));                        // its holder said on
    CHECK(g.mute[1] && g.mute[2]);
    g.apply(m.want(true));                        // asked again: the same
    CHECK(g.mute[1] && g.mute[2]);
    std::puts("PASS born muted: a call's node is touched once marked; every marked one to the state wanted");
}

void unmarked() {
    CallMicrophones m;
    Graph g;
    g.apply(m.appeared(3, 103));                 // never marked
    g.apply(m.want(false));
    g.apply(m.want(true));
    CHECK(!g.mute.count(3) && !m.marked(3));      // never touched
    g.apply(m.mark(999));                         // another node's mark
    CHECK(!g.mute.count(3));
    std::puts("PASS a call's node without the hook's mark is left alone");
}

void markFirst() {
    CallMicrophones m;
    Graph g;
    g.apply(m.want(false));
    CHECK(m.mark(104).empty());                   // the mark before the node is seen
    g.apply(m.appeared(4, 104));
    CHECK(g.mute.count(4) && !g.mute[4]);         // set at once when it is
    std::puts("PASS the mark may come before the node: set when the node is seen");
}

void wireplumberRestarts() {
    CallMicrophones m;
    Graph g;
    g.apply(m.appeared(5, 105));                 // a part's Call capture: it stays when WirePlumber goes
    g.apply(m.mark(105));
    g.apply(m.want(false));
    CHECK(!g.mute[5]);
    g.mute[5] = true;                             // the new hook mutes it again
    g.apply(m.mark(105));                         // and marks it again
    CHECK(!g.mute[5]);                            // the state wanted, set again
    m.gone(1);                                    // the canceller goes (unknown id: nothing)
    g.apply(m.appeared(7, 107));                 // its new one, born muted
    g.apply(m.mark(107));
    CHECK(!g.mute[7]);
    std::puts("PASS WirePlumber restarted: a new mark for a known node, and a new canceller, get the state wanted");
}

void graphGone() {
    CallMicrophones m;
    Graph g;
    g.apply(m.appeared(1, 101));
    g.apply(m.mark(101));
    g.apply(m.want(false));
    m.clear();                                    // the daemon is away
    CHECK(!m.muted() && !m.any());
    g.apply(m.appeared(9, 101));                 // the next daemon's, which counts its serials again
    CHECK(!g.mute.count(9));                      // not marked by its hook yet: the old daemon's marks are gone
    g.apply(m.mark(101));
    CHECK(!g.mute[9]);
    m.gone(9);
    CHECK(m.mark(101).empty() && !m.any());
    std::puts("PASS the graph gone and back: the state wanted is kept and set on what is marked; a gone node is forgotten");
}

void reconnect() {
    Backoff b;
    CHECK(b.next() == 50 && b.next() == 100 && b.next() == 200 && b.next() == 400 && b.next() == 500 && b.next() == 500);
    b.reset();
    CHECK(b.next() == 50);
    std::puts("PASS PipeWire tried again from 50 ms, doubling to 500 ms; from 50 ms again once connected");
}

int main() {
    kinds();
    bornMuted();
    unmarked();
    markFirst();
    wireplumberRestarts();
    graphGone();
    reconnect();
}
