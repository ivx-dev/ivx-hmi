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
enum class IntentKind {
    Select, Home, Persona,
    Next, Previous,  // of the open cards; after the last comes Home
    Dock,            // the card that is up: Home shows, its glyph stays
    Close,           // `target`, or what is up: the card leaves the stack. In settings: out of them, to what was there
    Settings,        // `target`: the plugin whose card there is meant, or empty
};

struct Intent {
    uint64_t request = 0;  // unique per origin
    std::string origin;    // launcher | card | system | projection fixture; glyph and encoder: switching, not opening
    IntentKind kind = IntentKind::Home;
    std::string target;    // Select: presentation identity
    bool personaVisible = true;  // Persona: desired visibility
    uint64_t epoch = 0;    // stable session identity from the observed projection
    std::optional<uint64_t> record = {};  // Projection::record it was made against; another one now: refused
};

// Nina's attention claim (IVX-HMI 20.6): a tool that shows its plugin's card was called and succeeded.
struct Claim {
    std::string id;
    uint64_t number = 0;   // rises within an id; one that is not higher changes nothing
    uint64_t epoch = 0;    // of the record that she was told: a claim made before a restart is not taken after it
    std::string feature;
    std::string tool, cause;  // for the log
    bool ended = false;    // the id is done and does not come back. No card moves for it
};

// Whether the car stands, from State Management. Not known is not parked.
enum class Car { Unknown, Parked, Ready, Driving };

// ---- Experience decision: correlated, fenced by decision identity.
enum class DecisionStatus { Pending, Denied, Done };  // Done: the record alone changed, L7 has nothing to apply
enum class Mode { Home, Full, External, Settings };

struct Decision {
    uint64_t decision = 0;
    uint64_t request = 0;
    uint64_t epoch = 0;
    DecisionStatus status = DecisionStatus::Pending;
    IntentKind kind = IntentKind::Home;
    std::string target;    // presentation identity; empty = Home (shell-owned); "settings"
    std::string feature;
    uint64_t generation = 0;
    Mode mode = Mode::Home;
    bool personaVisible = true;
    std::string reason;    // denial reason
    std::string section = {};  // Settings: the plugin whose card is meant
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

// A plugin whose expanded card is open: up, or docked to its glyph.
struct OpenCard {
    std::string feature, presentation;
    bool nina = false;  // who opened it: she, or the person
    bool up = false;    // at most one; it keeps its glyph
    bool operator==(const OpenCard& o) const {
        return feature == o.feature && presentation == o.presentation && nina == o.nina && up == o.up;
    }
};

// What the car's two dials are for now (IVX-HMI 20.8): L7 reads them by it and sends the request. None: not taken.
enum class Dials { None, Home, Card, Settings };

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
    // The record of the open cards (IVX-HMI 20.1), of what L7 has confirmed. `record` rises when one of these changes.
    uint64_t record = 0;
    std::vector<OpenCard> stack;  // the newest first; coming up again moves no card
    bool settings = false;        // they are up; no card is
    bool call = false;            // a call has the screen
    Dials dials = Dials::Home;
    Car car = Car::Unknown;
    bool text = false;            // text may be typed: the car is known to be parked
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
    // Something of the plugin goes on, or not; nothing: not known, its process is away.
    virtual void active(const std::string& feature, std::optional<bool> goesOn) = 0;
    virtual Decision claim(const Claim& claim) = 0;
    virtual void use(const std::string& feature) = 0;  // the person uses its card: its time starts anew
    virtual void call(bool hasScreen) = 0;
    virtual void car(Car state) = 0;
    // L7's process is away, or there again. Away: nothing is known to be shown. There again: it is told what to show, and
    // until it has shown that nobody's hand is taken for anything (EXP-T33). One that never says so is there.
    virtual void shown(bool there) { (void)there; }
    virtual void tick() = 0;  // about each second: cards go home, glyphs go
};

}  // namespace ivx::experience
