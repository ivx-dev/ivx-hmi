#pragma once

// The audio service on Theia's transport, for plugins: a node that is asked and
// that tells. Neither Qt nor Theia shows here; NodePort is its other side.
#include "Audio.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ivx::audio {

struct PluginAsk {
    enum What { Request, Renew, Release, Report, Route, Mute, Phase } what = Request;
    uint32_t plugin = 0;
    std::string start, service;
    std::string role;                 // which of the part's roles (Call); empty: its only one
    std::optional<FocusMode> mode;    // none: no such mode
    std::optional<Intent> intent;     // none: no such intent
    std::optional<bool> car;          // a call's route: the car, or the handset; none: no such route
    bool on = false;                  // a call's mute: on or off
    Millis duration = 0;
    LeaseId lease = 0;
    std::optional<CallPhase> phase;   // of the teller's link with the phone; none: no such phase
    uint64_t link = 0, revision = 0;
};
struct PluginAnswer {
    Reason reason = Reason::None;
    LeaseId lease = 0;
    LeaseState state = LeaseState::Requested;
    bool muted = false;  // the asking plugin's call is muted by the service now
};

// Which seat a turn was heard from.
struct Heard {
    enum Seat { NotDetermined, Driver, FrontPassenger, Rear } seat = NotDetermined;
    bool standIn = false;  // no microphone says it
    struct Reading {
        uint32_t beforeMs = 0, degrees = 0;  // before the turn's end; in the array's own count
    };
    std::vector<Reading> readings;  // the microphone array's while it heard a voice, the oldest first
};

// What the service decides, on its way to one process of one plugin.
class Teller {
public:
    virtual ~Teller() = default;  // waits for what is under way, at most about a second
    virtual void tell(const FocusEvent& event) = 0;  // returns at once
    virtual void close() = 0;                        // nothing more is told
    virtual bool closed() const = 0;                 // and its end would not wait any more
};

class AudioNode {
public:
    struct Host {
        virtual ~Host() = default;
        // On the node's thread. None: the service did not get to it, nothing was done.
        virtual std::optional<PluginAnswer> asked(const PluginAsk& ask) = 0;
        // On a third thread, whatever `asked` waits for. A turn's begin and end, ms of CLOCK_MONOTONIC. It returns at once.
        virtual Heard heard(uint64_t begins, uint64_t ends) = 0;
        // On a thread of its own: the address of this plugin's node has gone.
        virtual void gone(uint32_t plugin) = 0;
    };
    // None when there is no such transport here or the address is taken: `error`.
    static std::unique_ptr<AudioNode> start(Host& host, std::string* error);
    virtual ~AudioNode() = default;

    // `lost` (once, on the teller's thread): it does not listen, or is not there.
    virtual std::unique_ptr<Teller> teller(uint32_t plugin, std::function<void()> lost) = 0;
};

}  // namespace ivx::audio
