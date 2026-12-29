#include "Policy.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>

namespace ivx::audio {

namespace {

constexpr double Eps = 1e-6;
constexpr size_t Tombstones = 256;  // ended leases kept for idempotent release and late calls

bool same(const std::optional<double>& a, double b) { return a && std::fabs(*a - b) < Eps; }

std::string hex(uint64_t v) {
    char b[17];
    std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(v));
    return b;
}

}  // namespace

const char* name(LeaseState s) {
    switch (s) {
    case LeaseState::Requested: return "requested";
    case LeaseState::Delayed: return "delayed";
    case LeaseState::Pending: return "pending";
    case LeaseState::Active: return "active";
    case LeaseState::Suspended: return "suspended";
    case LeaseState::Released: return "released";
    case LeaseState::Revoked: return "revoked";
    case LeaseState::Denied: return "denied";
    }
    return "?";
}

const char* name(Notice n) {
    switch (n) {
    case Notice::None: return "none";
    case Notice::Granted: return "GAIN";
    case Notice::Restored: return "GAIN(restored)";
    case Notice::Loss: return "LOSS";
    case Notice::LossTransient: return "LOSS_TRANSIENT";
    case Notice::LossTransientCanDuck: return "LOSS_TRANSIENT_CAN_DUCK";
    }
    return "?";
}

const char* name(Reason r) {
    switch (r) {
    case Reason::None: return "none";
    case Reason::UnknownApp: return "unknown app";
    case Reason::UnknownStream: return "unknown stream";
    case Reason::UnknownLease: return "unknown lease";
    case Reason::NotOwner: return "not owner";
    case Reason::StaleEpoch: return "stale epoch";
    case Reason::StaleToken: return "stale token";
    case Reason::QueueFull: return "queue full";
    case Reason::Denied: return "denied by policy";
    case Reason::Expired: return "expired";
    case Reason::OwnerGone: return "owner gone";
    case Reason::BackendFailed: return "backend failed";
    case Reason::BackendTimeout: return "backend timeout";
    case Reason::BackendRestarted: return "backend restarted";
    case Reason::BackendDegraded: return "backend degraded";
    case Reason::Preempted: return "preempted";
    case Reason::UserIntent: return "user intent";
    case Reason::Released: return "released";
    case Reason::Superseded: return "superseded";
    case Reason::StaleBinding: return "stale binding";
    case Reason::InvalidValue: return "invalid value";
    case Reason::InUse: return "in use";
    }
    return "?";
}

const char* name(Property p) {
    switch (p) {
    case Property::StreamGain: return "StreamGain";
    case Property::StreamMute: return "StreamMute";
    case Property::MasterGain: return "MasterGain";
    case Property::MasterMute: return "MasterMute";
    }
    return "?";
}

// ---- Config.

Config Config::reference() {
    Config c;
    c.roles = {"media", "navigation", "nina_tts", "call", "system"};
    c.registrations = {{"radio", "media"}, {"mediaplayer", "media"},
                       {"navigation", "navigation"}, {"nina", "nina_tts"}};
    c.rules = {
        // §6: one foreground entertainment source; Nina and navigation duck it (§6 example gains).
        {"media", "media", Action::Replace, 1.0},
        {"media", "navigation", Action::Mix, 1.0},   // new media is ducked under navigation's rule
        {"media", "nina_tts", Action::Mix, 1.0},     // ... and under Nina's
        {"navigation", "media", Action::Duck, 0.25},
        {"navigation", "navigation", Action::Delay, 1.0},  // serialize; stale prompts expire
        {"navigation", "nina_tts", Action::Pause, 1.0},    // §6 example: suspend
        {"nina_tts", "media", Action::Duck, 0.15},
        {"nina_tts", "navigation", Action::Delay, 1.0},    // delay boundedly
        {"nina_tts", "nina_tts", Action::Replace, 1.0},
        // A call (IVX-IMP-003): two-way voice. It ducks music and the prompts, pauses Nina, and nobody ducks it:
        // they mix in under its duck, Nina waits for it, a second call is refused. No role here is a safety sound.
        {"call", "media", Action::Duck, 0.15},
        {"call", "navigation", Action::Duck, 0.4},
        {"call", "nina_tts", Action::Pause, 1.0},
        {"call", "call", Action::Deny, 1.0},
        {"call", "system", Action::Mix, 1.0},
        {"media", "call", Action::Mix, 1.0},
        {"navigation", "call", Action::Mix, 1.0},
        {"nina_tts", "call", Action::Delay, 1.0},
        // System: short sounds of a source (a phone's own tones). Mixed in; it ducks nothing and nothing ducks it.
        {"system", "media", Action::Mix, 1.0},
        {"system", "navigation", Action::Mix, 1.0},
        {"system", "nina_tts", Action::Mix, 1.0},
        {"system", "call", Action::Mix, 1.0},
        {"system", "system", Action::Mix, 1.0},
        {"media", "system", Action::Mix, 1.0},
        {"navigation", "system", Action::Mix, 1.0},
        {"nina_tts", "system", Action::Mix, 1.0},
    };
    return c;
}

const Rule* Config::rule(const std::string& incoming, const std::string& existing) const {
    for (const auto& r : rules)
        if (r.incoming == incoming && r.existing == existing) return &r;
    return nullptr;
}

double Config::trim(const std::string& role) const {
    const auto it = trims.find(role);
    return it == trims.end() ? 1.0 : it->second;
}

std::string Config::validate() const {
    if (roles.empty()) return "no roles";
    const std::set<std::string> known(roles.begin(), roles.end());
    if (known.size() != roles.size()) return "duplicate role";
    for (const auto& [app, role] : registrations)
        if (!known.count(role)) return "registration " + app + " names unknown role " + role;
    std::map<std::string, std::set<std::string>> units;  // unit -> the media.roles of its services
    for (const auto& [service, s] : services) {
        if (!known.count(s.role)) return "service " + service + " names unknown role " + s.role;
        if (s.unit.empty()) return "service " + service + " has no unit";
        auto& of = units[s.unit];
        // A unit has one service, or several told apart by media.role.
        if ((!of.empty() && (of.count("") || s.mediaRole.empty())) || !of.insert(s.mediaRole).second)
            return "two services of unit " + s.unit;
    }
    for (const auto& [role, t] : trims) {
        if (!known.count(role)) return "trim for unknown role " + role;
        if (!(t >= 0 && t <= 1)) return "trim out of range for " + role;
    }
    std::set<std::pair<std::string, std::string>> pairs;
    for (const auto& r : rules) {
        if (!known.count(r.incoming) || !known.count(r.existing)) return "rule names unknown role";
        if (!pairs.insert({r.incoming, r.existing}).second)
            return "conflicting rules for " + r.incoming + " over " + r.existing;
        if (r.action == Action::Duck && !(r.gain > 0 && r.gain < 1))
            return "duck gain out of range for " + r.incoming + " over " + r.existing;
    }
    if (pairs.size() != roles.size() * roles.size()) return "missing role pair";
    if (!confirmTimeout || !pauseTimeout || !maxTransient || !leaseTtl || !delayValidity)
        return "a bound is zero";
    if (!queueLimit) return "queue limit is zero";
    return {};
}

// ---- Policy.

Policy::Policy(Config config, Backend& backend, const Clock& clock, Entropy& entropy, uint64_t epoch)
    : config_(std::move(config)), backend_(backend), clock_(clock), entropy_(entropy), epoch_(epoch),
      binding_(config_.localControl) {}

void Policy::connect(FocusSink focus, StateSink state) {
    focus_ = std::move(focus);
    state_ = std::move(state);
    dirty_ = true;
    Scope scope(*this);
}

bool Policy::live(LeaseState s) {
    return s == LeaseState::Delayed || s == LeaseState::Pending || s == LeaseState::Active ||
           s == LeaseState::Suspended;
}

Action Policy::action(const Lease& by, const std::string& existingRole, double* gain) const {
    const Rule* r = config_.rule(by.role, existingRole);
    if (!r) return Action::Mix;
    if (gain) *gain = r->gain;
    // GAIN_TRANSIENT does not permit others to continue attenuated: a duck becomes a pause.
    if (r->action == Action::Duck && by.mode == FocusMode::GainTransient) return Action::Pause;
    return r->action;
}

Policy::Admission Policy::admission(const Lease& l, Reason* why) const {
    bool delay = false;
    for (const auto& [id, b] : leases_) {
        if (id == l.id || b.stream == l.stream || !admitted(b.state)) continue;
        const Action a = action(l, b.role);
        if (a == Action::Deny) {
            *why = Reason::Denied;
            return Admission::Deny;
        }
        // Wait while an admitted lease pauses this role (a newer lease is never
        // suspended by an older one, so it must not start under it either).
        delay = delay || a == Action::Delay || action(b, l.role) == Action::Pause;
    }
    return delay ? Admission::Delay : Admission::Yes;
}

void Policy::set(Lease& l, LeaseState state, Notice notice, Reason reason, bool resume) {
    l.state = state;
    FocusEvent e;
    e.revision = ++revision_;
    e.lease = l.id;
    e.stream = l.stream;
    e.pid = l.pid;
    e.state = state;
    e.notice = notice;
    e.reason = reason;
    e.resume = resume;
    e.correlation = l.correlation;
    outbox_.push_back(e);
    dirty_ = true;
}

void Policy::end(Lease& l, LeaseState state, Reason reason) {
    delayed_.erase(std::remove(delayed_.begin(), delayed_.end(), l.id), delayed_.end());
    set(l, state, state == LeaseState::Revoked ? Notice::Loss : Notice::None, reason);
}

void Policy::admit(Lease& l) {
    const Millis now = clock_.now();
    bool pauses = false;
    for (auto& [id, b] : leases_) {
        if (id == l.id || b.stream == l.stream || !live(b.state) || b.state == LeaseState::Delayed)
            continue;
        const Action a = action(l, b.role);
        if (a == Action::Replace) end(b, LeaseState::Revoked, Reason::Preempted);
        pauses = pauses || a == Action::Pause || a == Action::Replace;
    }
    l.seq = ++seq_;
    l.restored = false;
    l.expiry = now + (l.mode == FocusMode::Gain ? config_.leaseTtl : l.duration);
    // Two confirmations (what it ducks or silences, then its own stream), plus the
    // pause bound when it suspends someone.
    l.deadline = now + 2 * config_.confirmTimeout + (pauses ? config_.pauseTimeout : 0);
    set(l, LeaseState::Pending, Notice::None, Reason::None);
}

Policy::Lease* Policy::leaseOf(StreamId stream) {
    for (auto& [id, l] : leases_)
        if (l.stream == stream && live(l.state)) return &l;
    return nullptr;
}

const Policy::Stream* Policy::streamAt(uint64_t node) const {
    const auto n = nodes_.find(node);
    if (n == nodes_.end() || !n->second.stream) return nullptr;
    const auto s = streams_.find(n->second.stream);
    return s == streams_.end() ? nullptr : &s->second;
}

double Policy::duck(const Stream& s) const {
    double g = 1.0;
    for (const auto& [id, m] : leases_) {
        if (m.stream == s.id || !(admitted(m.state) || m.held)) continue;
        double gain = 1.0;
        if (action(m, s.role, &gain) == Action::Duck) g = std::min(g, gain);  // §7: strongest wins
    }
    return g;
}

bool Policy::settled(uint64_t node, Property p) const {
    const auto it = props_.find({node, p});
    if (it == props_.end() || !it->second.desired) return true;
    return !it->second.request && same(it->second.confirmed, *it->second.desired);
}

bool Policy::silent(uint64_t node) const {
    const auto n = nodes_.find(node);
    if (n == nodes_.end() || !n->second.info.running) return true;
    const auto m = props_.find({node, Property::StreamMute});
    return m != props_.end() && m->second.confirmed && *m->second.confirmed > 0.5;
}

bool Policy::affects(const Lease& l, const Stream& s) const {
    if (s.id == l.stream) return true;
    const Action a = action(l, s.role);
    return a == Action::Duck || a == Action::Pause || a == Action::Replace;
}

// What the lease ducks or silences is confirmed (step 1 of a grant).
bool Policy::othersReady(const Lease& l) const {
    if (reconciling_ || blocked(l)) return false;
    for (const auto& [node, n] : nodes_) {
        if (!n.stream || n.stream == l.stream) continue;
        const Stream& s = streams_.at(n.stream);
        const Action a = action(l, s.role);
        if (a == Action::Duck) {
            // Against the gain the duck requires now, not the desired value of the
            // last pass (which may not include this lease yet).
            const auto p = props_.find({node, Property::StreamGain});
            const bool applied = p != props_.end() && !p->second.request &&
                                 same(p->second.confirmed, config_.trim(s.role) * duck(s));
            if (!applied && !silent(node)) return false;
        } else if (a == Action::Pause || a == Action::Replace) {
            // Only a stream this lease actually silences: an admitted newer lease outranks it.
            bool outranks = false;
            for (const auto& [id, o] : leases_)
                if (o.stream == s.id && admitted(o.state)) outranks = true;
            if (!outranks && !silent(node)) return false;
        }
    }
    return true;
}

// The grant order: what the lease ducks or silences is confirmed, then its own
// stream is unmuted (step() desires that only now), then that is confirmed, then
// Active. A client that plays before its GAIN is not heard over an unducked source.
bool Policy::ready(const Lease& l) const {
    if (!othersReady(l)) return false;
    const auto own = streams_.find(l.stream);
    if (own == streams_.end()) return false;
    return !own->second.node || (settled(own->second.node, Property::StreamMute) &&
                                 settled(own->second.node, Property::StreamGain));
}

void Policy::lost(uint64_t node, Reason reason) {
    const Stream* s = streamAt(node);
    if (!s) return;
    for (auto& [id, l] : leases_)
        if (l.state == LeaseState::Pending && affects(l, *s)) end(l, LeaseState::Revoked, reason);
}

void Policy::degrade(uint64_t node) {
    dirty_ = true;
    lost(node, Reason::BackendDegraded);
}

bool Policy::degraded() const {
    for (const auto& [key, p] : props_)
        if (p.degraded) return true;
    for (const auto& [node, n] : nodes_)
        if (n.stream && n.info.own > 1 + Eps) return true;
    return false;
}

bool Policy::blocked(const Lease& l) const {
    for (const auto& [key, p] : props_) {
        if (!p.degraded) continue;
        const Stream* s = streamAt(key.first);
        if (s && affects(l, *s)) return true;
    }
    return false;
}

bool Policy::step() {
    bool changed = false;
    const Millis now = clock_.now();

    // Commands the backend did not confirm in time.
    std::vector<uint64_t> timedOut;
    for (auto& [key, p] : props_) {
        if (!p.request || now <= p.deadline) continue;
        requests_.erase(p.request);
        p.request = 0;
        p.failed = p.requested;
        p.confirmed.reset();
        timedOut.push_back(key.first);
        dirty_ = true;
    }
    for (const uint64_t node : timedOut) {
        lost(node, Reason::BackendTimeout);
        changed = true;
    }

    // Lease timers.
    for (auto& [id, l] : leases_) {
        if (!live(l.state)) continue;
        if (now >= l.expiry) {
            end(l, LeaseState::Revoked, Reason::Expired);
            changed = true;
        } else if (l.state == LeaseState::Pending && now > l.deadline) {
            end(l, LeaseState::Revoked, blocked(l) ? Reason::BackendDegraded : Reason::BackendTimeout);
            changed = true;
        }
    }

    // Suspension, newest first: an admitted lease suspends the older ones it pauses.
    std::vector<Lease*> order;
    for (auto& [id, l] : leases_)
        if (live(l.state) && l.state != LeaseState::Delayed) order.push_back(&l);
    std::sort(order.begin(), order.end(), [](const Lease* a, const Lease* b) { return a->seq > b->seq; });
    std::vector<const Lease*> winners;
    for (Lease* l : order) {
        bool hold = reconciling_;
        for (const Lease* m : winners)
            hold = hold || (m->stream != l->stream && action(*m, l->role) == Action::Pause);
        if (hold && admitted(l->state)) {
            l->pauseDeadline = now + config_.pauseTimeout;
            l->held = reconciling_;
            set(*l, LeaseState::Suspended, Notice::LossTransient,
                reconciling_ ? Reason::BackendRestarted : Reason::None);
            changed = true;
        } else if (!hold && l->state == LeaseState::Suspended) {
            const auto s = streams_.find(l->stream);
            const Intent intent = s == streams_.end() ? Intent::Stopped : s->second.intent;
            if (intent == Intent::Stopped || intent == Intent::SourceChanged) {
                end(*l, LeaseState::Revoked, Reason::UserIntent);
                changed = true;
                continue;
            }
            l->restored = true;
            l->held = false;
            l->deadline = now + 2 * config_.confirmTimeout;
            set(*l, LeaseState::Pending, Notice::None, Reason::None);
            changed = true;
        }
        if (admitted(l->state)) winners.push_back(l);
    }

    // Delayed requests, first in first out, each on its own merits.
    for (const LeaseId id : std::vector<LeaseId>(delayed_.begin(), delayed_.end())) {
        Lease& l = leases_.at(id);
        Reason why = Reason::None;
        switch (admission(l, &why)) {
        case Admission::Yes:
            delayed_.erase(std::remove(delayed_.begin(), delayed_.end(), id), delayed_.end());
            admit(l);
            changed = true;
            break;
        case Admission::Deny:
            end(l, LeaseState::Revoked, why);
            changed = true;
            break;
        case Admission::Delay: break;
        }
    }

    // The desired graph.
    std::map<Key, double> want;
    for (const auto& [node, n] : nodes_) {
        const Stream* s = streamAt(node);
        if (!s) {
            if (config_.unbound == UnboundPolicy::Mute) want[{node, Property::StreamMute}] = 1;
            continue;
        }
        want[{node, Property::StreamGain}] = config_.trim(s->role) * duck(*s);
        const Lease* l = nullptr;
        for (const auto& [id, o] : leases_)
            if (o.stream == s->id && live(o.state)) l = &o;
        bool mute = config_.muteWithoutLease;
        if (l && admitted(l->state)) mute = l->state == LeaseState::Pending && !othersReady(*l);
        else if (l && l->state == LeaseState::Suspended) mute = now >= l->pauseDeadline;
        want[{node, Property::StreamMute}] = mute ? 1 : 0;
    }
    if (base_) want[{MasterNode, Property::MasterGain}] = *base_;
    if (mute_) want[{MasterNode, Property::MasterMute}] = *mute_ ? 1 : 0;
    for (auto& [key, p] : props_)
        if (p.desired && !want.count(key)) p.desired.reset();
    for (const auto& [key, v] : want) {
        Prop& p = props_[key];
        if (!same(p.desired, v)) {
            p.desired = v;
            p.failed.reset();
            dirty_ = true;
        }
    }
    for (auto& [key, p] : props_) {  // a quiet degraded property is tried once more
        if (p.degraded && p.outside && now - *p.outside >= config_.retryQuiet) {
            p.degraded = false;
            p.failed.reset();
            p.outside = now;  // an outside change right after this write is a fight again
            dirty_ = true;
        }
    }
    if (backendEpoch_) {
        // What makes a stream quieter goes first: a stream that is not running is not
        // waited for (silent()), and it may start at this moment.
        const auto quieter = [](const Key& key, const Prop& p) {
            const bool mute = key.second == Property::StreamMute || key.second == Property::MasterMute;
            return mute ? *p.desired > 0.5 : p.confirmed && *p.desired < *p.confirmed;
        };
        for (const bool first : {true, false})
        for (auto& [key, p] : props_) {
            if (!p.desired || p.degraded || quieter(key, p) != first) continue;
            const double v = *p.desired;
            if (p.request ? std::fabs(p.requested - v) < Eps : same(p.confirmed, v)) continue;
            if (same(p.failed, v)) continue;
            const uint64_t id = ++nextRequest_;
            requests_[id] = {key, v};
            p.request = id;
            p.requested = v;
            p.deadline = now + config_.confirmTimeout;
            backend_.apply({backendEpoch_, id, key.first, key.second, v});
        }
    }

    // Grants: only what the backend has confirmed.
    for (Lease* l : std::vector<Lease*>(order.rbegin(), order.rend())) {
        if (l->state != LeaseState::Pending || !ready(*l)) continue;
        const auto s = streams_.find(l->stream);
        const bool playing = s != streams_.end() && s->second.intent == Intent::Playing;
        set(*l, LeaseState::Active, l->restored ? Notice::Restored : Notice::Granted, Reason::None,
            l->restored && playing);
        changed = true;
    }
    for (auto& [id, l] : leases_) {
        if (l.state != LeaseState::Active) continue;
        const auto s = streams_.find(l.stream);
        if (s == streams_.end()) continue;
        const bool ducked = duck(s->second) < 1 - Eps;
        if (ducked != l.ducked) {
            l.ducked = ducked;
            set(l, LeaseState::Active, ducked ? Notice::LossTransientCanDuck : Notice::Restored, Reason::None,
                !ducked && s->second.intent == Intent::Playing);
        }
    }

    if (reconciling_ && backendEpoch_ && requests_.empty()) {
        bool done = true;
        for (const auto& [key, p] : props_)
            if (p.desired && !same(p.confirmed, *p.desired) && !same(p.failed, *p.desired)) done = false;
        if (done) {
            reconciling_ = false;
            dirty_ = true;
            changed = true;
        }
    }
    return changed;
}

void Policy::evaluate() {
    for (int i = 0; i < 16 && step(); ++i) {}
}

void Policy::prune() {
    size_t ended = 0;
    for (const auto& [id, l] : leases_) ended += !live(l.state);
    for (auto it = leases_.begin(); ended > Tombstones && it != leases_.end();) {
        if (!live(it->second.state)) {
            it = leases_.erase(it);
            --ended;
        } else {
            ++it;
        }
    }
}

void Policy::finish() {
    evaluate();
    prune();
    while (!outbox_.empty()) {
        std::vector<FocusEvent> events;
        events.swap(outbox_);
        if (focus_)
            for (const auto& e : events) focus_(e);
    }
    if (dirty_) {
        dirty_ = false;
        ++revision_;  // every published state has its own revision (consumers drop older ones)
        if (state_) state_(snapshot());
    }
}

// ---- Clients.

Registered Policy::registerStream(const ClientId& client, const std::string& name) {
    Scope scope(*this);
    Registered r;
    r.epoch = epoch_;
    const auto role = config_.registrations.find(client.app);
    if (role == config_.registrations.end()) {
        r.reason = Reason::UnknownApp;
        return r;
    }
    return add(client, name, role->second, {});
}

Registered Policy::registerService(const ClientId& client, const std::string& service) {
    Scope scope(*this);
    Registered r;
    r.epoch = epoch_;
    const auto s = config_.services.find(service);
    if (s == config_.services.end() || !s->second.clients.count(client.app)) {
        r.reason = Reason::UnknownStream;  // the same for both: a caller learns nothing
        return r;
    }
    // One client speaks for a unit, all its roles; each role once.
    for (const auto& [id, other] : streams_)
        if (other.unit == s->second.unit && (other.name == service || other.owner.app != client.app)) {
            r.reason = Reason::InUse;
            return r;
        }
    return add(client, service, s->second.role, s->second.unit, s->second.mediaRole);
}

bool Policy::granted(StreamId stream) const {
    for (const auto& [id, l] : leases_)
        if (l.stream == stream && l.state == LeaseState::Active) return true;
    return false;
}

bool Policy::held(StreamId stream) const {
    for (const auto& [id, l] : leases_)
        if (l.stream == stream && (l.state == LeaseState::Active || l.state == LeaseState::Suspended)) return true;
    return false;
}

std::optional<std::string> Policy::undeclared(const StreamInfo& stream) const {
    if (stream.unit.empty()) return std::nullopt;
    bool several = false;
    for (const auto& [name, s] : config_.services) {
        if (s.unit != stream.unit) continue;
        if (s.mediaRole.empty() || s.mediaRole == stream.mediaRole) return std::nullopt;
        several = true;
    }
    if (!several) return std::nullopt;
    return stream.mediaRole;
}

Registered Policy::add(const ClientId& client, const std::string& name, const std::string& role,
                       const std::string& unit, const std::string& mediaRole) {
    Registered r;
    r.epoch = epoch_;
    Stream s;
    s.id = ++nextStream_;
    s.owner = client;
    s.name = name;
    s.role = role;
    s.unit = unit;
    s.mediaRole = mediaRole;
    s.token = hex(entropy_.next()) + hex(entropy_.next());
    streams_[s.id] = s;
    r.stream = s.id;
    r.role = s.role;
    r.token = s.token;
    for (auto& [node, n] : nodes_)
        if (!n.stream) bind(node);
    dirty_ = true;
    return r;
}

Response Policy::request(const ClientId& client, StreamId stream, const std::string& token, uint64_t epoch,
                         FocusMode mode, Millis duration, uint64_t correlation) {
    Scope scope(*this);
    Response r;
    r.epoch = epoch_;
    const auto s = streams_.find(stream);
    if (epoch != epoch_) r.reason = Reason::StaleEpoch;
    else if (s == streams_.end()) r.reason = Reason::UnknownStream;
    else if (s->second.owner.pid != client.pid) r.reason = Reason::NotOwner;
    else if (s->second.token != token) r.reason = Reason::StaleToken;
    if (r.reason != Reason::None) return r;

    if (Lease* old = leaseOf(stream)) end(*old, LeaseState::Revoked, Reason::Superseded);
    Lease l;
    l.id = ++nextLease_;
    l.stream = stream;
    l.pid = client.pid;
    l.role = s->second.role;
    l.token = hex(entropy_.next()) + hex(entropy_.next());
    l.mode = mode;
    l.duration = mode == FocusMode::Gain ? 0
                 : (duration == 0 || duration > config_.maxTransient ? config_.maxTransient : duration);
    l.correlation = correlation;
    Lease& lease = leases_[l.id] = l;
    r.lease = lease.id;
    r.token = lease.token;

    Reason why = Reason::None;
    switch (admission(lease, &why)) {
    case Admission::Deny:
        set(lease, LeaseState::Denied, Notice::None, why);
        break;
    case Admission::Delay:
        if (delayed_.size() >= config_.queueLimit) {
            set(lease, LeaseState::Denied, Notice::None, why = Reason::QueueFull);
        } else {
            lease.expiry = clock_.now() + config_.delayValidity;
            delayed_.push_back(lease.id);
            set(lease, LeaseState::Delayed, Notice::None, Reason::None);
        }
        break;
    case Admission::Yes:
        admit(lease);
        break;
    }
    r.state = lease.state;  // as decided now; a grant follows as an event, never in the reply
    r.reason = why;
    return r;
}

Reason Policy::check(const ClientId& client, uint64_t epoch, const Lease& l, const std::string& token) const {
    if (epoch != epoch_) return Reason::StaleEpoch;
    if (l.pid != client.pid) return Reason::NotOwner;
    if (l.token != token) return Reason::StaleToken;
    return Reason::None;
}

Reason Policy::renew(const ClientId& client, LeaseId lease, const std::string& token, uint64_t epoch) {
    Scope scope(*this);
    if (epoch != epoch_) return Reason::StaleEpoch;
    const auto it = leases_.find(lease);
    if (it == leases_.end()) return Reason::UnknownLease;
    Lease& l = it->second;
    if (const Reason why = check(client, epoch, l, token); why != Reason::None) return why;
    if (!live(l.state)) return Reason::Expired;
    if (l.mode != FocusMode::Gain) return Reason::Denied;  // transient leases have a bounded life
    if (l.state != LeaseState::Delayed) l.expiry = clock_.now() + config_.leaseTtl;
    return Reason::None;
}

Reason Policy::release(const ClientId& client, LeaseId lease, const std::string& token, uint64_t epoch) {
    Scope scope(*this);
    if (epoch != epoch_) return Reason::StaleEpoch;
    const auto it = leases_.find(lease);
    if (it == leases_.end()) return Reason::UnknownLease;
    Lease& l = it->second;
    if (const Reason why = check(client, epoch, l, token); why != Reason::None) return why;
    if (live(l.state)) end(l, LeaseState::Released, Reason::Released);
    return Reason::None;  // idempotent: releasing an ended lease changes nothing
}

Reason Policy::reportIntent(const ClientId& client, StreamId stream, Intent intent) {
    Scope scope(*this);
    const auto s = streams_.find(stream);
    if (s == streams_.end()) return Reason::UnknownStream;
    if (s->second.owner.pid != client.pid) return Reason::NotOwner;
    s->second.intent = intent;
    dirty_ = true;
    if (intent == Intent::Stopped || intent == Intent::SourceChanged)
        if (Lease* l = leaseOf(stream); l && l->state == LeaseState::Suspended)
            end(*l, LeaseState::Revoked, Reason::UserIntent);
    return Reason::None;
}

int Policy::endMedia() {
    Scope scope(*this);
    int ended = 0;
    for (auto& [id, l] : leases_) {
        if (l.role != "media" || !live(l.state)) continue;
        if (const auto s = streams_.find(l.stream); s != streams_.end()) s->second.intent = Intent::Stopped;
        end(l, LeaseState::Revoked, Reason::UserIntent);
        ++ended;
    }
    dirty_ = true;
    return ended;
}

void Policy::unbind(Stream& s) {
    if (const auto n = nodes_.find(s.node); n != nodes_.end()) n->second.stream = 0;
    s.node = 0;
}

void Policy::clientGone(uint64_t pid) {
    Scope scope(*this);
    for (auto& [id, l] : leases_)
        if (l.pid == pid && live(l.state)) end(l, LeaseState::Revoked, Reason::OwnerGone);
    for (auto it = streams_.begin(); it != streams_.end();) {
        if (it->second.owner.pid == pid) {
            unbind(it->second);
            it = streams_.erase(it);
            dirty_ = true;
        } else {
            ++it;
        }
    }
}

// ---- Master control and L8.

Reason Policy::installBinding(const Binding& binding) {
    Scope scope(*this);
    if (binding.revision < binding_.revision || (binding.revision == binding_.revision && binding.id != binding_.id))
        return Reason::StaleBinding;
    binding_ = binding;
    dirty_ = true;
    return Reason::None;
}

Reason Policy::setUserVolume(const Binding& binding, uint64_t epoch, double gain) {
    Scope scope(*this);
    if (epoch != epoch_) return Reason::StaleEpoch;
    if (binding != binding_) return Reason::StaleBinding;
    if (!(gain >= 0 && gain <= 1)) return Reason::InvalidValue;
    base_ = gain;
    dirty_ = true;
    return Reason::None;
}

Reason Policy::stepUserVolume(const Binding& binding, uint64_t epoch, int steps) {
    Scope scope(*this);
    if (epoch != epoch_) return Reason::StaleEpoch;
    if (binding != binding_) return Reason::StaleBinding;
    double current = 0;
    if (base_) {
        current = *base_;  // where AUD is taking it
    } else if (const auto it = props_.find({MasterNode, Property::MasterGain});
               it != props_.end() && it->second.confirmed) {
        current = *it->second.confirmed;
    }
    const double step = config_.volumeStep;
    base_ = std::clamp(std::round(current / step + steps) * step, 0.0, 1.0);
    dirty_ = true;
    return Reason::None;
}

Reason Policy::setUserMute(const Binding& binding, uint64_t epoch, bool mute) {
    Scope scope(*this);
    if (epoch != epoch_) return Reason::StaleEpoch;
    if (binding != binding_) return Reason::StaleBinding;
    mute_ = mute;
    dirty_ = true;
    return Reason::None;
}

void Policy::observeActivity(const ActivityContext& context) {
    Scope scope(*this);
    activity_ = context;
    dirty_ = true;
}

void Policy::tick() { Scope scope(*this); }

// ---- Backend events.

bool Policy::backendEvent(uint64_t epoch) {
    if (epoch == backendEpoch_ && epoch) return true;
    ++ignored_;  // from an earlier backend incarnation: dropped
    dirty_ = true;
    return false;
}

void Policy::bind(uint64_t node) {
    Node& n = nodes_.at(node);
    if (n.stream) return;
    // The token names the registration, the pid must match it: a token alone is not
    // authentication while every application runs as the same user.
    Stream* match = nullptr;
    int candidates = 0;
    for (auto& [id, s] : streams_) {
        if (s.node) continue;
        if (!s.unit.empty()) {
            if (s.unit != n.info.unit) continue;
            // A unit's only part takes its stream whatever it names; of several, each takes the media.role it declared.
            // A stream naming none of them stays unbound: muted, as every stream nobody registered.
            if (!s.mediaRole.empty() && s.mediaRole != n.info.mediaRole) continue;
            match = &s;  // one registration per unit and role
            candidates = 1;
            break;
        }
        if (s.owner.pid != n.info.pid) continue;
        if (!n.info.token.empty()) {
            if (s.token == n.info.token) match = &s;
        } else {
            ++candidates;
            match = &s;
        }
    }
    if (n.info.token.empty() && candidates != 1) match = nullptr;
    if (!match) return;
    match->node = node;
    n.stream = match->id;
    dirty_ = true;
}

void Policy::applied(uint64_t epoch, uint64_t request, double value) {
    Scope scope(*this);
    if (!backendEvent(epoch)) return;
    const auto it = requests_.find(request);
    if (it == requests_.end()) {
        ++ignored_;
        return;
    }
    const Key key = it->second.first;
    requests_.erase(it);
    const auto p = props_.find(key);
    if (p == props_.end() || p->second.request != request) return;  // superseded by a newer command
    p->second.request = 0;
    p->second.confirmed = value;
    dirty_ = true;
}

void Policy::failed(uint64_t epoch, uint64_t request, const std::string&) {
    Scope scope(*this);
    if (!backendEvent(epoch)) return;
    const auto it = requests_.find(request);
    if (it == requests_.end()) {
        ++ignored_;
        return;
    }
    const Key key = it->second.first;
    requests_.erase(it);
    const auto p = props_.find(key);
    if (p == props_.end() || p->second.request != request) return;
    p->second.request = 0;
    p->second.failed = p->second.requested;
    dirty_ = true;
    lost(key.first, Reason::BackendFailed);
}

void Policy::observed(uint64_t epoch, const PropertyValue& value) {
    Scope scope(*this);
    if (!backendEvent(epoch)) return;
    Prop& p = props_[{value.node, value.property}];
    const bool ours = p.request && std::fabs(p.requested - value.value) < Eps;
    p.confirmed = value.value;
    dirty_ = true;
    if (!p.desired || ours || same(p.desired, value.value)) return;
    // Another writer moved a property AUD owns: publish it (done: confirmed). A second
    // change within the window is a fight: stop writing it. Otherwise re-apply once
    // (evaluate() sends the command).
    const Millis now = clock_.now();
    const bool fight = p.degraded || (p.outside && now - *p.outside <= config_.fightWindow);
    p.outside = now;
    if (fight) {
        if (!p.degraded) {
            p.degraded = true;
            degrade(value.node);
        }
    } else {
        p.failed.reset();
    }
}

void Policy::appeared(uint64_t epoch, const StreamInfo& stream) {
    Scope scope(*this);
    if (!backendEvent(epoch)) return;
    nodes_[stream.node] = {stream, 0};
    props_[{stream.node, Property::StreamGain}].confirmed = stream.gain;
    props_[{stream.node, Property::StreamMute}].confirmed = stream.muted ? 1 : 0;
    bind(stream.node);
    dirty_ = true;
}

void Policy::gone(uint64_t epoch, uint64_t node) {
    Scope scope(*this);
    if (!backendEvent(epoch)) return;
    const auto n = nodes_.find(node);
    if (n == nodes_.end()) return;
    if (n->second.stream) streams_.at(n->second.stream).node = 0;
    const bool bound = n->second.stream;
    nodes_.erase(n);
    for (const Property p : {Property::StreamGain, Property::StreamMute}) {
        const auto it = props_.find({node, p});
        if (it == props_.end()) continue;
        if (it->second.request) requests_.erase(it->second.request);
        props_.erase(it);
    }
    if (bound)  // a player may open its next stream before it closes the last
        for (auto& [other, info] : nodes_)
            if (!info.stream) bind(other);
    dirty_ = true;
}

void Policy::running(uint64_t epoch, uint64_t node, bool running) {
    Scope scope(*this);
    if (!backendEvent(epoch)) return;
    if (const auto n = nodes_.find(node); n != nodes_.end()) n->second.info.running = running;
    dirty_ = true;
}

void Policy::ownVolume(uint64_t epoch, uint64_t node, double volume) {
    Scope scope(*this);
    if (!backendEvent(epoch)) return;
    if (const auto n = nodes_.find(node); n != nodes_.end()) n->second.info.own = volume;
    dirty_ = true;
}

void Policy::restarted(uint64_t epoch, const BackendSnapshot& snapshot) {
    Scope scope(*this);
    // A new backend incarnation: everything known about the graph is replaced by its
    // snapshot; leases stay but are suspended until the snapshot is reconciled.
    backendEpoch_ = epoch;
    reconciling_ = true;
    requests_.clear();
    props_.clear();
    nodes_.clear();
    for (auto& [id, s] : streams_) s.node = 0;
    for (const auto& v : snapshot.values) props_[{v.node, v.property}].confirmed = v.value;
    for (const auto& info : snapshot.streams) {
        nodes_[info.node] = {info, 0};
        props_[{info.node, Property::StreamGain}].confirmed = info.gain;
        props_[{info.node, Property::StreamMute}].confirmed = info.muted ? 1 : 0;
    }
    for (auto& [node, n] : nodes_) bind(node);
    dirty_ = true;
}

// ---- Views.

LeaseState Policy::state(LeaseId lease) const {
    const auto it = leases_.find(lease);
    return it == leases_.end() ? LeaseState::Denied : it->second.state;
}

Snapshot Policy::snapshot() const {
    Snapshot s;
    s.epoch = epoch_;
    s.revision = revision_;
    s.backendEpoch = backendEpoch_;
    s.degraded = degraded();
    s.binding = binding_;
    s.activity = activity_;
    s.ignored = ignored_;
    auto confirmed = [&](uint64_t node, Property p) -> std::optional<double> {
        const auto it = props_.find({node, p});
        return it == props_.end() ? std::nullopt : it->second.confirmed;
    };
    const auto master = confirmed(MasterNode, Property::MasterGain);
    const auto masterMute = confirmed(MasterNode, Property::MasterMute);
    s.baseGain = master.value_or(0);
    s.userMute = masterMute && *masterMute > 0.5;
    for (const auto& [id, l] : leases_)
        if (live(l.state)) s.leases.push_back({l.id, l.stream, l.role, l.mode, l.state, l.expiry});
    for (const auto& [id, st] : streams_) {
        StreamView v;
        v.stream = id;
        v.app = st.owner.app;
        v.role = st.role;
        v.node = st.node;
        v.policyGain = config_.trim(st.role) * duck(st);
        v.intent = st.intent;
        if (st.node) {
            const auto g = confirmed(st.node, Property::StreamGain);
            const auto m = confirmed(st.node, Property::StreamMute);
            v.muted = !m || *m > 0.5;
            v.confirmed = settled(st.node, Property::StreamGain) && settled(st.node, Property::StreamMute);
            v.effectiveGain = (v.muted || !g || !master || s.userMute) ? 0 : *master * *g;
        }
        s.streams.push_back(v);
    }
    for (const auto& [node, n] : nodes_) {
        if (n.stream) continue;
        const auto m = confirmed(node, Property::StreamMute);
        s.unbound.push_back({node, n.info.pid, n.info.app, n.info.mediaRole, m && *m > 0.5});
    }
    return s;
}

}  // namespace ivx::audio
