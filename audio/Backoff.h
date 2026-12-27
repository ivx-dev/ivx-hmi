#pragma once

// How soon PipeWire is tried again after the connection is lost or refused: 50 ms, doubling to 500 ms; from 50 ms again
// once the graph is known. A call's microphone born muted stays so while the service is away, but the sooner it is back,
// the sooner a call is heard (and a mute asked is applied).

#include <algorithm>

namespace ivx::audio {

class Backoff {
public:
    static constexpr long First = 50, Most = 500;  // ms
    long next() {
        const long d = delay_;
        delay_ = std::min(delay_ * 2, Most);
        return d;
    }
    void reset() { delay_ = First; }

private:
    long delay_ = First;
};

}  // namespace ivx::audio
