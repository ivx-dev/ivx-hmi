#pragma once

#include "Experience.h"

#include <map>

namespace ivx::experience {

// Nina Live's numbers (nina-kiosk ha-ui/www/nina: side.html `return_after`, twice for a page the person tapped;
// nina-card.js INFO_MS), but for the glyphs: Live has five, 400 pixels have room for four.
constexpr uint64_t NinasCardMs = 90'000, PersonsCardMs = 180'000, AnswersGlyphMs = 600'000;
constexpr size_t Glyphs = 4;

// The first executable L8 (Foundation v0.1, §3): small, deterministic, explicit
// selection order only. It owns the desired experience and is the single
// decision producer. No preemption, focus arbitration, control remapping or
// ontology policy. Replaced later by a Metis Director adapter behind the same
// interface and the same contract tests.
class Reference final : public Experience {
public:
    using Clock = std::function<uint64_t()>;  // monotonic, ms
    explicit Reference(Clock clock = {});
    std::string name() const override { return "L8 reference (deterministic)"; }
    void connect(DecisionSink decisions, ProjectionSink projections) override;
    void registry(const RegistryInput& input) override;
    Decision submit(const Intent& intent) override;
    void feedback(const Feedback& feedback) override;
    Projection projection() const override { return state_; }
    void audio(const AudioObservation& observation) override;
    void active(const std::string& feature, std::optional<bool> goesOn) override;
    Decision claim(const Claim& claim) override;
    void use(const std::string& feature) override;
    void call(bool hasScreen) override;
    void car(Car state) override;
    void shown(bool there) override;
    void tick() override;

private:
    const Feature* feature(const std::string& id) const;
    const Feature* owner(const std::string& presentation, const Presentation** found = nullptr) const;
    Decision decide(const Intent& intent);
    Decision home(uint64_t request, std::string reason);
    Decision persona(uint64_t request, bool visible);
    void publish(const Decision& decision);
    void changed();
    void fence(const std::string& why);

    struct Entry {
        OpenCard card;
        uint64_t left = 0;    // when it was last up
        bool went = false;    // something of it went on while it was open
    };
    // What a pending decision does to the record when L7 has applied it.
    struct Effect {
        enum { Open, Claimed, Switched } how = Open;
        std::string close;
    };
    using Entries = std::vector<Entry>;
    Entries::iterator open(const std::string& feature);
    std::optional<bool> goes(const std::string& feature) const;
    Decision bring(const Feature& feature, const Presentation& presentation, uint64_t request, Effect effect);
    Decision step(const Intent& intent, bool forward);
    void put(const Feature& feature, const std::string& presentation, const Effect& effect, bool up);
    void docked(const std::string& feature);
    void trim();

    Clock clock_;
    Entries open_;
    std::string up_, before_;  // the feature whose card is up; that was, before settings
    uint64_t used_ = 0;        // when the card that is up was last used
    Effect effect_;
    std::map<std::string, bool> goes_;
    struct Held { std::string id; uint64_t number; bool ended; };
    std::vector<Held> claims_;  // the oldest first, a bounded number

    DecisionSink decisions_;
    ProjectionSink projections_;
    RegistryInput registry_;
    Projection state_;
    uint64_t sequence_ = 0;
    bool blind_ = false;       // L7 is away, or new and has shown nothing yet
    std::optional<Decision> pending_;  // presentation decision awaiting feedback
    std::optional<Decision> persona_;  // persona decision awaiting feedback
    std::string appliedFeature_;
    uint64_t appliedGeneration_ = 0;
};

}  // namespace ivx::experience
