#pragma once

#include "Fm.h"

// The receiver this service is for: a USB RTL-SDR, its IQ demodulated here (IVX-INF 4.2: "Evaluate USB RTL-SDR IQ
// capture ... One owner opens the dongle. FM is first. Stereo, RDS and DAB+ require separate evidence and capability
// flags."). A port left open: BLOCKED, there is no receiver to write it against. It is always unavailable, and its band
// says no stereo and no RDS until each has its evidence.
namespace ivx::fm {

class RtlSdr : public Tuner {
public:
    Taken tune(Hz, uint64_t) override { return Unavailable; }
    Taken seek(Hz, int, uint64_t) override { return Unavailable; }
    Taken snapshot(uint64_t) override { return Unavailable; }
    void cancel(uint64_t) override {}
    void mute(bool) override {}
};

}  // namespace ivx::fm
