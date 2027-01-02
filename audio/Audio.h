#pragma once

// IVX Audio Manager (AUD): the playback-focus contract of the first increment
// (IVX-AUD v0.1 §5-§8, §19). Plain C++ values: no Qt, no PipeWire, no
// transport. One cabin zone, playback only (no capture, no telephony).
//
// Who decides what: roles come from trusted registration (Config), never from
// a caller. A lease is granted (Active) only after the backend confirms the
// enforcement it needs. L8 activity context is recorded, never acted on.

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace ivx::audio {

using Millis = uint64_t;  // monotonic milliseconds

// The time source. The core never reads a system clock: tests drive a fake one.
struct Clock {
    virtual ~Clock() = default;
    virtual Millis now() const = 0;
};

// Token bytes, injected like the clock: random in the product (Random.h),
// deterministic in tests. A token must not be derivable from the epoch and a count.
struct Entropy {
    virtual ~Entropy() = default;
    virtual uint64_t next() = 0;
};

// A control binding (§19.2 AudioControlIntent): identity and revision. AUD admits
// a control intent only under the binding trusted policy last installed.
struct Binding {
    std::string id;
    uint64_t revision = 0;
    bool operator==(const Binding& o) const { return id == o.id && revision == o.revision; }
    bool operator!=(const Binding& o) const { return !(*this == o); }
};

// ---- Requests and lease lifecycle (§5, §8).
enum class FocusMode { Gain, GainTransient, GainTransientMayDuck };
enum class LeaseState { Requested, Delayed, Pending, Active, Suspended, Released, Revoked, Denied };
// What a lease holder is told (§5). Restored (GAIN as a notification): eligible
// again, or no longer ducked, after a transient loss.
enum class Notice { None, Granted, Restored, Loss, LossTransient, LossTransientCanDuck };
enum class Reason {
    None,
    UnknownApp,        // registration: no trusted role for this application
    UnknownStream,
    UnknownLease,
    NotOwner,          // the caller does not own the stream or lease (cross-client)
    StaleEpoch,        // an AUD service epoch other than the current one
    StaleToken,
    QueueFull,
    Denied,            // policy: incompatible with a live lease
    Expired,
    OwnerGone,         // the client process ended
    BackendFailed,
    BackendTimeout,
    BackendRestarted,
    BackendDegraded,   // a second writer moved an AUD-owned property twice
    Preempted,         // replaced by a new source of the same kind
    UserIntent,        // the user stopped or changed the source while suspended
    Released,
    Superseded,        // the same stream requested again
    StaleBinding,      // a control intent under a binding AUD did not install
    InvalidValue,
    InUse,             // another client speaks for this service
    NoDevice,          // a call's route: no Bluetooth card of a phone is there
};
// User playback intent, reported by the functional service (§7: separate from
// policy suspension; a lease release never undoes a manual pause or stop).
enum class Intent { Playing, Paused, Stopped, SourceChanged };
enum class CallPhase { None, Ringing, Active };  // of a telephone call, as Capture and the node port know it

const char* name(LeaseState);
const char* name(Notice);
const char* name(Reason);

// Authenticated by the transport (the host, in this increment), not by JSON.
// While every application runs as one user (agl-driver), pid and application
// name identify a client only as far as the launcher that started it vouches.
struct ClientId {
    uint64_t pid = 0;
    std::string app;
};

using StreamId = uint64_t;
using LeaseId = uint64_t;

struct Registered {
    Reason reason = Reason::None;  // None: registered
    StreamId stream = 0;
    std::string role;   // assigned by Config, reported back
    std::string token;  // opaque; the client may set it on its PipeWire stream (ivx.aud.stream)
    uint64_t epoch = 0;
};

struct Response {
    LeaseState state = LeaseState::Denied;  // Pending, Delayed or Denied; never Active at once
    Reason reason = Reason::None;
    LeaseId lease = 0;
    std::string token;
    uint64_t epoch = 0;
};

// ---- Published events and state (§19.2: FocusStateChanged, AudioStateChanged, AudioSnapshot).
struct FocusEvent {
    uint64_t revision = 0;   // AUD's own revision; never compared with L8's
    LeaseId lease = 0;
    StreamId stream = 0;
    uint64_t pid = 0;        // the holder: the transport delivers to it
    LeaseState state = LeaseState::Requested;
    Notice notice = Notice::None;
    Reason reason = Reason::None;
    bool resume = false;     // Restored: resume playback (only if the user's intent is still Playing)
    uint64_t correlation = 0;
};

struct LeaseView {
    LeaseId lease = 0;
    StreamId stream = 0;
    std::string role;
    FocusMode mode = FocusMode::Gain;
    LeaseState state = LeaseState::Requested;
    Millis expiry = 0;
};

struct StreamView {
    StreamId stream = 0;
    std::string app, role;
    uint64_t node = 0;          // 0: not bound to a graph node yet
    double policyGain = 1.0;    // role trim x strongest duck (desired)
    double effectiveGain = 0;   // confirmed: master x stream gain, 0 when muted or unknown
    bool muted = true;          // confirmed mute (true while unknown)
    bool confirmed = false;     // the graph confirmed the desired gain and mute
    Intent intent = Intent::Playing;
};

struct UnboundView {
    uint64_t node = 0;
    uint64_t pid = 0;
    std::string app, mediaRole;
    bool muted = false;  // confirmed
};

struct ActivityContext {  // ActivityContextChanged (L8 -> AUD): an observation only
    std::string activity;
    uint64_t generation = 0;
    std::string presentation;
    uint64_t revision = 0;  // L8's revision, recorded for correlation
};

struct Snapshot {
    uint64_t epoch = 0;          // AUD service epoch
    uint64_t revision = 0;
    uint64_t backendEpoch = 0;
    double baseGain = 0;         // the user's master volume as confirmed (shown on the control)
    bool userMute = false;       // confirmed
    bool degraded = false;       // some property is degraded (two writers fighting)
    Binding binding;             // the installed control binding
    std::vector<LeaseView> leases;  // live leases (delayed, pending, active, suspended)
    std::vector<StreamView> streams;
    std::vector<UnboundView> unbound;
    ActivityContext activity;    // last observed, for trace correlation only
    uint64_t ignored = 0;        // stale backend confirmations and events dropped
};

// ---- Policy configuration (§6, §7). Illustrative values; not a final schema.
enum class Action { Mix, Duck, Pause, Replace, Delay, Deny };

struct Rule {
    std::string incoming, existing;  // roles: what `incoming` does to a live `existing`
    Action action = Action::Mix;
    double gain = 1.0;               // Duck: policy gain applied to `existing`
};

// A system part that plays for somebody else (mpd for the radio's plugin): the
// client asks, the unit's process makes the sound. From the platform's table and
// the installed manifests, never from a caller.
// A platform entry with several roles is one Service per role, all of one unit: each
// binds only the streams whose media.role names it (`mediaRole`, as plugins write the
// role: "Call"). A unit's only Service has none, and binds its stream whatever it names.
struct Service {
    std::string unit, role;
    std::set<std::string> clients;  // applications that may speak for it
    std::string mediaRole;          // of a unit with several: the media.role its streams name
};

enum class UnboundPolicy { Mute, Allow };

struct Config {
    std::vector<std::string> roles;
    std::map<std::string, std::string> registrations;  // application -> role (trusted)
    std::map<std::string, Service> services;           // name -> whose sound it is (trusted)
    std::map<std::string, double> trims;               // role -> trim (default 1.0)
    std::vector<Rule> rules;                            // every ordered pair of roles
    Millis confirmTimeout = 500;   // a command not confirmed within this fails
    Millis pauseTimeout = 1000;    // a suspended client that has not paused by then is muted
    Millis maxTransient = 15000;   // longest transient lease
    Millis leaseTtl = 30000;       // a long-lived lease lives this long per renewal
    Millis delayValidity = 5000;   // a delayed request is dropped after this
    double volumeStep = 0.05;      // one step of a relative volume control (a dial detent, a button)
    Millis fightWindow = 2000;     // two outside changes to one property this close: degraded
    Millis retryQuiet = 30000;     // a degraded property is written once more after this quiet
    // The preapproved local control: the System UI's master volume and mute work
    // before L8 has installed anything (AUD-EXP-P06).
    Binding localControl{"systemui.master", 1};
    size_t queueLimit = 4;         // delayed requests, over all clients
    UnboundPolicy unbound = UnboundPolicy::Mute;  // a stream nobody registered
    bool muteWithoutLease = true;  // a registered stream is audible only under a lease

    // Media, Navigation prompt and Nina TTS, with §6/§7's illustrative values.
    static Config reference();
    // Empty when valid; otherwise the first problem found.
    std::string validate() const;
    const Rule* rule(const std::string& incoming, const std::string& existing) const;
    double trim(const std::string& role) const;
};

}  // namespace ivx::audio
