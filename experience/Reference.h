#pragma once

#include "Experience.h"

namespace ivx::experience {

// The first executable L8 (Foundation v0.1, §3): small, deterministic, explicit
// selection order only. It owns the desired experience and is the single
// decision producer. No preemption, focus arbitration, control remapping or
// ontology policy. Replaced later by a Metis Director adapter behind the same
// interface and the same contract tests.
class Reference final : public Experience {
public:
    Reference();
    std::string name() const override { return "L8 reference (deterministic)"; }
    void connect(DecisionSink decisions, ProjectionSink projections) override;
    void registry(const RegistryInput& input) override;
    Decision submit(const Intent& intent) override;
    void feedback(const Feedback& feedback) override;
    Projection projection() const override { return state_; }
    void audio(const AudioObservation& observation) override;

private:
    const Feature* feature(const std::string& id) const;
    const Feature* owner(const std::string& presentation, const Presentation** found = nullptr) const;
    Decision decide(const Intent& intent);
    Decision home(uint64_t request, std::string reason);
    void publish(const Decision& decision);
    void changed();
    void fence(const std::string& why);

    DecisionSink decisions_;
    ProjectionSink projections_;
    RegistryInput registry_;
    Projection state_;
    uint64_t sequence_ = 0;
    std::optional<Decision> pending_;  // presentation decision awaiting feedback
    std::optional<Decision> persona_;  // persona decision awaiting feedback
    std::string appliedFeature_;
    uint64_t appliedGeneration_ = 0;
};

}  // namespace ivx::experience
