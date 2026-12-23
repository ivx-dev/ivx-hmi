// Test driver only: runs ivx's native composition with ivx's own rig, the one
// the integrated scenarios (S01, S02, S05, S06) use.
#include <memory>

#include "rig.hh"
// After the contract types.
#include "tests/dial/bridge.hh"

namespace ivx_dial {
namespace {
std::unique_ptr<Rig> rig;
}  // namespace

void reset() {
    rig.reset();
    rig = std::make_unique<Rig>();
}
void stop() { rig.reset(); }

Shell shell() {
    const auto s = read(rig->shell);
    return {s.mirror, s.now, s.pending_revision != 0, static_cast<uint32_t>(s.expected_hz),
            s.outcome.phase, s.outcome.effect_revision};
}

Shell turn(uint64_t sequence, int detents) {
    auto event = rig->turn_event(sequence, 5, read(rig->shell).now);
    event.detents = detents;
    rig->deliver(event);
    return shell();
}

void withhold_effects() {
    inspect(rig->radio, [](auto& state) { return state.withhold = true; });
}

Shell provider_deadline() {
    inspect(rig->radio, [](auto& state) { return state.now = 200; });
    rt::post_info(rig->radio, "deadline");
    read(rig->radio);
    return shell();
}

Shell expire_grant() {
    inspect(rig->shell, [](auto& state) { return state.now = state.grant.valid_until_ns; });
    return shell();
}

unsigned tunes() { return read(rig->radio).tunes; }

}  // namespace ivx_dial
