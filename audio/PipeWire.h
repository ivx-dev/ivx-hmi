#pragma once

// The PipeWire backend (IVX-AUD §14.1, step 4): the four AUD properties on a
// live PipeWire graph, behind the same Backend interface as the simulated one.
//
// What it reads and writes (see Backend.h):
//   StreamGain / StreamMute  Props.volume / Props.mute on a playback stream
//                            node (media.class Stream/Output/Audio).
//   MasterGain / MasterMute  the same on the default sink: the metadata
//                            "default" key default.audio.sink when a session
//                            manager sets it, else the Audio/Sink with the
//                            highest priority.session. On a sound device's
//                            sink the mute is Props.mute with Props.softMute.
// Props.channelVolumes is never written: it is the client's own volume.
//
// The graph's own plumbing is not an application: a node with node.link-group
// (AGL's role loopbacks, filter chains) is never a stream AUD sees, and never
// the master unless the session manager names it the default sink.
//
// A command is confirmed when the node reports the value back in a Props param
// event (or at once, if it already holds it); a node that answers with an error
// fails it. A changed value with nothing pending is another writer: observed().
//
// Trust: StreamInfo.pid and .uid are pipewire.sec.pid and .uid, which the daemon takes from the
// socket's peer credentials, not the application.process.id the client claims.
// A client whose pid PipeWire does not know gets pid 0, so it never binds.
//
// A new stream is muted by the session manager's hook (meta-ivx), some time after it
// appears, and then marked by it: metadata "ivx-aud", key "muted", the value the
// node's serial. That mute is the stream's birth, not a value AUD answers: the
// stream is announced, or is in the snapshot, once it is marked, so AUD's own
// writes come after the hook's and the hook never undoes one. What the stream's
// mute is says nothing: its client may have started it muted. A stream without the
// mark is announced after birthMute(), and reported: the hook is not at work.
//
// Threads: PipeWire runs on its own thread loop. apply() may be called from any
// thread and never calls back. Events are queued and delivered by pump(), on
// the caller's thread; the wake callback (from the PipeWire thread) says when
// there is something to pump. A lost daemon is reconnected every 500 ms; each
// connection is a new epoch, announced by restarted() with the whole graph once
// it has been read.

#include "Backend.h"
#include "CallCard.h"
#include "CallMute.h"
#include <atomic>
#include <functional>
#include <memory>
#include <string>

namespace ivx::audio {

// A node of the graph's own plumbing (node.link-group) and what it does to the
// sound that passes through it. Read only: AUD never writes one.
struct PlumbingNode {
    uint64_t node = 0;  // object serial
    std::string name;   // node.name
    double volume = 1;  // Props.volume
    bool muted = false;
};

class PipeWireBackend : public Backend, public CallCard, public CallMute {
public:
    // remote: the daemon's socket name (empty: PIPEWIRE_REMOTE or "pipewire-0").
    explicit PipeWireBackend(std::string remote = {});
    ~PipeWireBackend() override;
    PipeWireBackend(const PipeWireBackend&) = delete;
    PipeWireBackend& operator=(const PipeWireBackend&) = delete;

    void attach(BackendEvents& events) { events_ = &events; }
    void onWake(std::function<void()> wake);  // set before start()

    // Every plumbing node's volume and mute, as first reported and on each change.
    // Called from pump(). For evidence (aud-graph-check); set before start().
    void onPlumbing(std::function<void(const PlumbingNode&)> plumbing);

    // How long a stream may wait for the hook's mark; 0: announced as it is, for a
    // graph without the hook and for a watcher. Set before start().
    void birthMute(int ms);
    // A stream announced without the mark. Called from pump(); set before start().
    void onUnmarked(std::function<void(const StreamInfo&)> unmarked);
    // A call's node (CallMute.h) that the hook has not marked within 1 s: left alone; said once, by its node.name.
    // Called from pump().
    void onUnmarkedCall(std::function<void(const std::string& name)> report);
    size_t attempts() const;  // connections tried so far
    // The hook's metadata object went away (false: the session manager stopped) or is
    // back after that (true). Not called for the first one. Called from pump(); set
    // before start().
    void onMarks(std::function<void(bool there)> changed);

    // Starts the thread loop and connects. False if PipeWire could not be set
    // up at all (error() says why); a daemon that is not there yet is not an
    // error: the backend keeps trying.
    bool start();

    void apply(const Command& command) override;
    // The phone's Bluetooth card (device.api bluez5): its Profile param set to `carProfile` or to "off". The device's
    // own EnumProfile names the profiles; the first card that has the one asked for is set. Not waited for: WirePlumber
    // then connects or drops the SCO link, and the phone's report says what came of it.
    CallCard::Outcome route(bool car) override;
    // A call's mute (CallMute.h): Props mute on every call's node the session manager's hook has marked (born muted);
    // kept, and set on such a node when it is marked (again: WirePlumber restarted). Failed only before start().
    CallMute::Outcome mute(bool on) override;
    CallMute::Presence present() override;  // Unknown until the first look at the graph is done
    void carProfile(std::string name);  // set before start(); default "audio-gateway", PipeWire's for a phone as the gateway
    size_t pump();  // deliver queued events here; returns how many

    uint64_t epoch() const;      // current connection's epoch, 0 before the first
    bool connected() const;      // connected and the graph read
    std::string error() const;   // the last connection or setup error
    size_t stale() const;        // commands for an earlier epoch, dropped

    // Props.channelVolumes of a node as last reported (the client's own volume;
    // AUD never writes it). Empty if unknown. For evidence and tests.
    std::vector<float> channelVolumes(uint64_t node) const;
    bool masterSoftMute() const;     // Props.softMute there, for evidence and tests
    bool masterIsDevice() const;     // that sink belongs to a sound device
    std::string masterName() const;  // node.name of the sink the master properties are on

    struct Impl;

private:
    BackendEvents* events_ = nullptr;
    std::unique_ptr<Impl> impl_;
};

}  // namespace ivx::audio
