#pragma once

// IVX Experience (L8): the logical contract (IVX Experience Foundation v0.1, §4).
// Semantics, not a wire schema: plain C++ values, no Qt Quick, QML, plugin
// loading or Wayland. Asynchronous in meaning: decisions and projections are
// published to sinks; feedback arrives later and may be late or stale.

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace ivx::experience {

// ---- Registry input: what Core reports, per feature, with a revision.
enum class Eligibility { Eligible, Disabled, Failed };
enum class Readiness { Idle, Starting, Ready };

struct Presentation {
    std::string id;    // stable, "<feature>.<name>"
    std::string kind;  // full | card | external | persona (hosting kind)
};

struct Feature {
    std::string id;
    uint64_t generation = 0;  // Core's feature generation; a change invalidates sessions
    Eligibility eligibility = Eligibility::Eligible;
    Readiness readiness = Readiness::Idle;
    std::string reason;  // why not eligible, if not
    std::vector<Presentation> presentations;
};

struct RegistryInput {
    uint64_t revision = 0;
    std::vector<Feature> features;
};

// ---- Experience intent: a request from L7 (or later, another origin).
enum class IntentKind { Select, Home, Persona };

struct Intent {
    uint64_t request = 0;  // unique per origin
    std::string origin;    // launcher | card | system | projection fixture
    IntentKind kind = IntentKind::Home;
    std::string target;    // Select: presentation identity
    bool personaVisible = true;  // Persona: desired visibility
    uint64_t epoch = 0;    // stable session identity from the observed projection
};

// ---- Experience decision: correlated, fenced by decision identity.
enum class DecisionStatus { Pending, Denied };
enum class Mode { Home, Full, External };

struct Decision {
    uint64_t decision = 0;
    uint64_t request = 0;
    uint64_t epoch = 0;
    DecisionStatus status = DecisionStatus::Pending;
    IntentKind kind = IntentKind::Home;
    std::string target;    // presentation identity; empty = Home (shell-owned)
    std::string feature;
    uint64_t generation = 0;
    Mode mode = Mode::Home;
    bool personaVisible = true;
    std::string reason;    // denial reason
};

// ---- Application feedback: what L7 actually did with a decision.
enum class Outcome { Applied, Failed };

struct Feedback {
    uint64_t decision = 0;
    uint64_t epoch = 0;
    uint64_t generation = 0;
    Outcome outcome = Outcome::Applied;
    std::optional<std::string> presentation;  // absent = unavailable, empty ID = observed Home
    bool personaVisible = true;
    uint64_t layoutRevision = 0;
    std::string reason;
};

// ---- Audio observation (AUD -> L8, IVX-AUD §19.2 FocusStateChanged and
// AudioStateChanged): confirmed audio state. An observation, never a command:
// L8 consumes it and AUD's revision is never compared with L8's own.
struct AudioStream {
    std::string feature;     // the registered application (functional adapter)
    std::string role;        // as AUD assigned it
    bool audible = false;    // holds confirmed focus, unmuted
    double effectiveGain = 0;
};

struct AudioObservation {
    uint64_t epoch = 0;      // AUD service epoch
    uint64_t revision = 0;   // AUD's revision, within its epoch
    bool snapshot = false;   // a full snapshot (after (re)connecting), not a delta
    double baseGain = 0;     // confirmed master gain
    bool userMute = false;
    bool degraded = false;
    std::vector<AudioStream> streams;
};

// ---- Experience projection: the current state, for L7 and observers.
struct Projection {
    uint64_t epoch = 0;
    uint64_t revision = 0;        // publication sequence within this session
    uint64_t layoutRevision = 0;  // latest confirmed L7 measurement
    std::string desired;  // presentation identity; empty = Home
    std::string applied;  // last confirmed identity, including during invalidation
    bool appliedValid = true;  // only valid + empty denotes confirmed Home
    std::optional<uint64_t> pendingPersona;
    std::optional<uint64_t> pending;  // decision awaiting feedback
    std::string pendingTarget;
    std::string activity;             // activity of the applied presentation
    std::vector<std::string> activities;  // running activities (not stopped by Home)
    bool desiredPersona = true;
    bool appliedPersona = true;
    std::string status;   // last denial, failure or invalidation, for the user
    uint64_t ignored = 0; // late or foreign acknowledgements seen and ignored
    // Observed audio (from AUD, confirmed): activities that are audible now. Audio
    // and visual attention are independent: audible need not be applied.
    std::vector<std::string> audible;
    uint64_t audioEpoch = 0, audioRevision = 0;  // AUD's, for correlation only
};

class Experience {
public:
    using DecisionSink = std::function<void(const Decision&)>;
    using ProjectionSink = std::function<void(const Projection&)>;

    virtual ~Experience() = default;
    virtual std::string name() const = 0;
    virtual void connect(DecisionSink decisions, ProjectionSink projections) = 0;
    virtual void registry(const RegistryInput& input) = 0;
    virtual Decision submit(const Intent& intent) = 0;
    virtual void feedback(const Feedback& feedback) = 0;
    virtual Projection projection() const = 0;
    // Confirmed audio state from AUD. Optional for an implementation: the default
    // ignores it, and nothing in L8 waits for it.
    virtual void audio(const AudioObservation& observation) { (void)observation; }
};

}  // namespace ivx::experience
