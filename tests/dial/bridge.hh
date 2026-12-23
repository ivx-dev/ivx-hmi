// M0-AC05's dial path: the plain interface between the Qt host and the native
// composition (ivx sitl/native: PeripheralHost, L8's Experience, the Shell,
// the Radio double and MapCamera on real Theia mailboxes). The Qt side gets
// what the Shell (L7) holds. It gets nothing from the radio double except the
// count of requests it received, which only the checks read. The contract's C
// types (ivxapi.pb.h) come first: each side has them under its own path.
#pragma once
#include <cstdint>

namespace ivx_dial {

struct Shell {
    system_ivxapi_RadioSnapshot station{};  // the station the Shell holds; reason OK if any
    uint64_t now = 0;                       // the Shell's logical clock
    bool pending = false;                   // a TuneStep in flight
    uint32_t requested_hz = 0;              // what the last step asked for
    system_ivxapi_Phase phase{};            // the last outcome's phase
    uint64_t effect_revision = 0;           // and the state revision it names
};

void reset();  // a fresh composition: snapshot read, L8's binding applied
void stop();
Shell shell();
// One PhysicalEvent of the rotary into the Shell's mailbox, settled. The
// device's own sequence starts at 11 after reset (the binding is cut at 10).
Shell turn(uint64_t sequence, int detents);
void withhold_effects();    // the radio double accepts steps and applies none
Shell provider_deadline();  // the radio double's deadline timer fires
Shell expire_grant();       // the Shell's clock reaches the end of the grant
unsigned tunes();           // TuneSteps the radio double received

}  // namespace ivx_dial
