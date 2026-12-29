#pragma once

// The playback-focus policy core for one cabin zone (IVX-AUD §5-§8, §19).
// Single-threaded and linearizable: every call runs to completion; backend
// confirmations arrive later as BackendEvents. Time comes from a Clock; call
// tick() when time has passed (the host runs a timer, tests advance a fake clock).
//
// What it decides, in order, after every change:
//   1. Suspension: a lease is suspended while another admitted lease pauses its
//      role (Action::Pause; GAIN_TRANSIENT turns a Duck into a Pause).
//   2. Delayed requests are admitted, first in first out, when nothing delays
//      or denies them any more.
//   3. The desired graph: per stream, gain = role trim x the strongest duck
//      (minimum, §7) and mute unless it may sound; master gain and mute = the
//      user's. Unbound streams follow Config::unbound.
//   4. Commands for every property whose desired value differs from the
//      confirmed one.
//   5. A pending lease becomes Active in this order: every stream it ducks is
//      confirmed at its new gain and every stream it suspends is silent (idle,
//      or muted after pauseTimeout); only then is its own stream unmuted; once
//      that is confirmed, Active. Its own stream stays muted until then, so a
//      client that plays before its GAIN is not heard.
//
// Bounds: a pending lease that is not Active within two confirmTimeouts (plus
// pauseTimeout when it suspends someone) is revoked; the winner never waits on
// a loser's cooperation beyond pauseTimeout: then the loser is muted.
// A second writer: an outside change to a property AUD owns is published and
// re-applied once. A second change to it within fightWindow means two writers
// are fighting: that property is degraded and AUD stops writing it (no write
// loop). Changes further apart are separate incidents. After retryQuiet without
// an outside change AUD writes it once more; if that holds it is no longer degraded.
// A client whose own volume is above 1.0 undoes AUD's gain without touching it: the
// snapshot says degraded while it lasts. AUD cannot repair that, and refuses nobody
// for it: one loud application must not keep a prompt from being heard.

#include "Audio.h"
#include "Backend.h"
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <set>

namespace ivx::audio {

class Policy : public BackendEvents {
public:
    using FocusSink = std::function<void(const FocusEvent&)>;
    using StateSink = std::function<void(const Snapshot&)>;

    // `epoch`: this service incarnation (a restarted AUD gets a new one).
    Policy(Config config, Backend& backend, const Clock& clock, Entropy& entropy, uint64_t epoch);

    void connect(FocusSink focus, StateSink state);
    uint64_t epoch() const { return epoch_; }
    const Config& config() const { return config_; }

    // ---- Clients (registered functional adapters).
    Registered registerStream(const ClientId& client, const std::string& name);
    // The stream of a system part (Config::services), bound by its unit, never by the
    // caller's pid. One client at a time speaks for a service.
    Registered registerService(const ClientId& client, const std::string& service);
    // A stream of a unit whose parts are told apart by media.role, naming none of them: its role as it named it.
    std::optional<std::string> undeclared(const StreamInfo& stream) const;
    Response request(const ClientId& client, StreamId stream, const std::string& token, uint64_t epoch,
                     FocusMode mode, Millis duration = 0, uint64_t correlation = 0);
    Reason renew(const ClientId& client, LeaseId lease, const std::string& token, uint64_t epoch);
    Reason release(const ClientId& client, LeaseId lease, const std::string& token, uint64_t epoch);
    Reason reportIntent(const ClientId& client, StreamId stream, Intent intent);
    void clientGone(uint64_t pid);  // owner death: its leases are revoked, its streams unbound
    // Nina, asked by the person to stop what plays (her sound_stop): every live lease of the media role ends for good,
    // its holder told LOSS (UserIntent): the radio stops, a film pauses until a person plays it again. A call, guidance,
    // a system tone and her own voice are not touched. How many ended: 0, nothing of the media role played.
    int endMedia();

    // ---- The System UI's master control (AudioControlIntent, L7 -> AUD).
    // Admitted only under the binding trusted policy last installed (at start the
    // preapproved local control), in this service epoch. An older revision is refused.
    Reason installBinding(const Binding& binding);
    const Binding& binding() const { return binding_; }
    Reason setUserVolume(const Binding& binding, uint64_t epoch, double gain);
    Reason setUserMute(const Binding& binding, uint64_t epoch, bool mute);
    // Relative: `steps` of Config::volumeStep from the value AUD is moving to (not
    // the last confirmed one), so steps given before a confirmation all count.
    Reason stepUserVolume(const Binding& binding, uint64_t epoch, int steps);

    // ---- L8 (ActivityContextChanged): recorded for correlation, never acted on.
    void observeActivity(const ActivityContext& context);

    void tick();
    Snapshot snapshot() const;
    LeaseState state(LeaseId lease) const;
    // The stream has a lease that is granted now (Active): what a call's route asks of its part.
    bool granted(StreamId stream) const;
    // The stream's turn still stands: granted, or suspended for a while (a transient loss). A call's mute lasts so long.
    bool held(StreamId stream) const;

    // ---- BackendEvents.
    void applied(uint64_t epoch, uint64_t request, double value) override;
    void failed(uint64_t epoch, uint64_t request, const std::string& why) override;
    void observed(uint64_t epoch, const PropertyValue& value) override;
    void appeared(uint64_t epoch, const StreamInfo& stream) override;
    void gone(uint64_t epoch, uint64_t node) override;
    void running(uint64_t epoch, uint64_t node, bool running) override;
    void ownVolume(uint64_t epoch, uint64_t node, double volume) override;
    void restarted(uint64_t epoch, const BackendSnapshot& snapshot) override;

private:
    struct Stream {
        StreamId id = 0;
        ClientId owner;
        std::string name, role, token;
        std::string unit;  // of a system part; empty: the stream is the owner's own
        std::string mediaRole;  // of a unit with several parts: the media.role it binds
        uint64_t node = 0;
        Intent intent = Intent::Playing;
    };
    struct Node {
        StreamInfo info;
        StreamId stream = 0;  // 0: unbound
    };
    struct Lease {
        LeaseId id = 0;
        StreamId stream = 0;
        uint64_t pid = 0;
        std::string role, token;
        FocusMode mode = FocusMode::Gain;
        Millis duration = 0;        // transient: bounded lifetime once admitted
        LeaseState state = LeaseState::Requested;
        uint64_t seq = 0;           // admission order: a newer lease suspends an older one
        Millis expiry = 0;          // validity (Delayed) or lifetime (admitted)
        Millis deadline = 0;        // Pending: Active by then, or revoked
        Millis pauseDeadline = 0;   // Suspended: the stream is muted after this
        bool restored = false;      // Pending again after a suspension
        bool ducked = false;        // told LossTransientCanDuck
        bool held = false;          // suspended by a backend restart: its ducks still hold
        uint64_t correlation = 0;
    };
    using Key = std::pair<uint64_t, Property>;  // node, property
    struct Prop {
        std::optional<double> desired, confirmed;
        uint64_t request = 0;          // in flight, 0: none
        double requested = 0;
        Millis deadline = 0;
        std::optional<Millis> outside; // last outside change (or retry write)
        bool degraded = false;         // fighting another writer: not written
        std::optional<double> failed;  // a value the backend could not apply: not retried
    };
    enum class Admission { Yes, Delay, Deny };
    // Every public call runs in a scope; the outermost one re-evaluates, then
    // delivers events and the snapshot (sinks may call back in).
    struct Scope {
        Policy& p;
        explicit Scope(Policy& q) : p(q) { ++p.depth_; }
        ~Scope() { if (--p.depth_ == 0) p.finish(); }
    };

    static bool live(LeaseState s);
    static bool admitted(LeaseState s) { return s == LeaseState::Pending || s == LeaseState::Active; }
    Action action(const Lease& by, const std::string& existingRole, double* gain = nullptr) const;
    Admission admission(const Lease& l, Reason* why) const;
    void admit(Lease& l);
    void set(Lease& l, LeaseState state, Notice notice, Reason reason, bool resume = false);
    void end(Lease& l, LeaseState state, Reason reason);
    void evaluate();
    bool step();
    double duck(const Stream& s) const;
    bool silent(uint64_t node) const;
    bool settled(uint64_t node, Property p) const;
    bool ready(const Lease& l) const;
    bool othersReady(const Lease& l) const;
    bool affects(const Lease& l, const Stream& s) const;
    void lost(uint64_t node, Reason reason);
    void degrade(uint64_t node);
    bool blocked(const Lease& l) const;  // needs a degraded property
    bool degraded() const;               // fighting a writer, or a client above 1.0
    void bind(uint64_t node);
    void unbind(Stream& s);
    Registered add(const ClientId& client, const std::string& name, const std::string& role,
                   const std::string& unit, const std::string& mediaRole = {});
    Lease* leaseOf(StreamId stream);
    const Stream* streamAt(uint64_t node) const;
    Reason check(const ClientId& client, uint64_t epoch, const Lease& l, const std::string& token) const;
    bool backendEvent(uint64_t epoch);
    void finish();
    void prune();

    Config config_;
    Backend& backend_;
    const Clock& clock_;
    Entropy& entropy_;
    const uint64_t epoch_;
    FocusSink focus_;
    StateSink state_;
    std::map<StreamId, Stream> streams_;
    std::map<uint64_t, Node> nodes_;
    std::map<LeaseId, Lease> leases_;  // live leases and recent tombstones
    std::deque<LeaseId> delayed_;
    std::map<Key, Prop> props_;
    std::map<uint64_t, std::pair<Key, double>> requests_;  // in flight: request -> property, value
    std::vector<FocusEvent> outbox_;   // delivered when a call has finished
    Binding binding_;
    std::optional<double> base_;       // the user's master gain, once AUD owns it
    std::optional<bool> mute_;         // the user's master mute, once AUD owns it
    uint64_t backendEpoch_ = 0;
    bool reconciling_ = true;          // until the backend's snapshot is reconciled
    bool dirty_ = true;
    int depth_ = 0;
    uint64_t nextStream_ = 0, nextLease_ = 0, nextRequest_ = 0, seq_ = 0, revision_ = 0;
    uint64_t ignored_ = 0;             // stale confirmations and events dropped
    ActivityContext activity_;
};

}  // namespace ivx::audio
