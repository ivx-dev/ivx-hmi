#pragma once

// Where a call is heard (IVX-IMP-003, the call's sound): the phone's Bluetooth card. Only oFono's audio agent may
// connect a card, and in the image that agent is WirePlumber; so the audio service sets the card's profile, and
// WirePlumber then connects the SCO link (the car) or lets it go (the handset). Behind this seam: PipeWire's device in
// the service, a stand-in in tests.

namespace ivx::audio {

class CallCard {
public:
    enum class Outcome { Done, NoCard, Failed };  // Failed: there is a card, and it has no such profile
    virtual ~CallCard() = default;
    // car: the card's hands-free profile, the call in the car; else its profile off, the call in the handset.
    virtual Outcome route(bool car) = 0;
};

}  // namespace ivx::audio
