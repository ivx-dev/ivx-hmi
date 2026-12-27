#pragma once

// The backend adapter interface (IVX-AUD §14.1, step 1 Q4). AUD asks for a
// property value; the backend writes it and confirms what it reads back. The
// simulated backend comes first, a PipeWire backend second.
//
// The properties, exactly (all values linear amplitude, never the cubic scale
// of the WirePlumber mixer API or wpctl):
//   StreamGain  Props.volume on the client's own stream node, 0..1. The client's
//               own volume is Props.channelVolumes on the same node, which AUD
//               never writes; PipeWire multiplies the two. (To be shown on a
//               graph in step 4; if the client's write overwrites it, revisit.)
//   StreamMute  Props.mute on the client's stream node (1 = muted).
//   MasterGain  Props.volume on the default sink, 0..1 (the user's base gain).
//   MasterMute  Props.mute on the default sink.
// Master properties use node 0 ("the default sink"). Nodes are named by their
// object serial, never by their id: ids are reused.
//
// Rules: apply() never calls back into the core (deliver later, from the event
// loop). Every event carries the backend epoch; a new epoch means the backend
// restarted and its snapshot replaces everything known before.

#include <cstdint>
#include <string>
#include <vector>

namespace ivx::audio {

enum class Property { StreamGain, StreamMute, MasterGain, MasterMute };
const char* name(Property);

constexpr uint64_t MasterNode = 0;

struct Command {
    uint64_t epoch = 0;    // backend epoch the command is for
    uint64_t request = 0;  // AUD's request id, echoed in the confirmation
    uint64_t node = 0;
    Property property = Property::StreamGain;
    double value = 0;      // gain, or 0/1 for mute
};

// What the graph knows about a playback stream. AUD decides the binding.
struct StreamInfo {
    uint64_t node = 0;       // object serial
    uint64_t pid = 0;        // pipewire.sec.pid
    std::string app;         // application.name
    std::string mediaRole;   // media.role, as the client set it (not trusted)
    std::string token;       // ivx.aud.stream, if the client set it (not authentication)
    bool running = false;    // the node is processing (not idle, paused or suspended)
    double gain = 1.0;       // current StreamGain (Props.volume)
    bool muted = false;      // current StreamMute
    std::string unit;        // the service the process belongs to, a unit or "user:NAME" (Unit.h, ownerOf), or empty
    double own = 1.0;        // the client's own volume, its loudest channel; never written by AUD
    uint32_t uid = UINT32_MAX;  // pipewire.sec.uid
};

struct PropertyValue {
    uint64_t node = 0;
    Property property = Property::StreamGain;
    double value = 0;
};

struct BackendSnapshot {
    std::vector<StreamInfo> streams;
    std::vector<PropertyValue> values;  // current values of the properties AUD may own
};

class Backend {
public:
    virtual ~Backend() = default;
    virtual void apply(const Command& command) = 0;
};

// The core's side: what a backend reports. Implemented by Policy.
class BackendEvents {
public:
    virtual ~BackendEvents() = default;
    // The command took effect; `value` is what was read back.
    virtual void applied(uint64_t epoch, uint64_t request, double value) = 0;
    virtual void failed(uint64_t epoch, uint64_t request, const std::string& why) = 0;
    // A property changed without a command from AUD (another writer, or the client).
    virtual void observed(uint64_t epoch, const PropertyValue& value) = 0;
    virtual void appeared(uint64_t epoch, const StreamInfo& stream) = 0;
    virtual void gone(uint64_t epoch, uint64_t node) = 0;
    virtual void running(uint64_t epoch, uint64_t node, bool running) = 0;
    // The client's own volume changed. It multiplies with AUD's gain: above 1.0 it undoes it.
    virtual void ownVolume(uint64_t, uint64_t /*node*/, double) {}
    // The backend (re)started with a new epoch; the snapshot is the whole graph.
    virtual void restarted(uint64_t epoch, const BackendSnapshot& snapshot) = 0;
};

}  // namespace ivx::audio
