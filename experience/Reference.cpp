#include "Reference.h"
#include <algorithm>
#include <atomic>

namespace ivx::experience {

Reference::Reference() {
    // All M0 peers are in this process. A replacement writer starts a new session.
    static std::atomic<uint64_t> sessions{0};
    state_.epoch = ++sessions;
}

void Reference::connect(DecisionSink decisions, ProjectionSink projections) {
    decisions_ = std::move(decisions);
    projections_ = std::move(projections);
    changed();
}

const Feature* Reference::feature(const std::string& id) const {
    for (const auto& f : registry_.features) if (f.id == id) return &f;
    return nullptr;
}

const Feature* Reference::owner(const std::string& presentation, const Presentation** found) const {
    for (const auto& f : registry_.features)
        for (const auto& p : f.presentations)
            if (p.id == presentation) {
                if (found) *found = &p;
                return &f;
            }
    return nullptr;
}

void Reference::publish(const Decision& decision) {
    if (decisions_) decisions_(decision);
}

void Reference::changed() {
    ++state_.revision;
    if (projections_) {
        const auto snapshot = state_;
        projections_(snapshot);
    }
}

// A newer decision, removal, failure or generation change fences the pending
// one: its feedback will be ignored when (if) it arrives.
void Reference::fence(const std::string& why) {
    if (!pending_) return;
    pending_.reset();
    state_.pending.reset();
    state_.pendingTarget.clear();
    state_.desired = state_.appliedValid ? state_.applied : std::string();
    if (!why.empty()) state_.status = why;
}

Decision Reference::home(uint64_t request, std::string reason) {
    Decision d;
    d.decision = ++sequence_;
    d.request = request;
    d.epoch = state_.epoch;
    d.kind = IntentKind::Home;
    d.mode = Mode::Home;
    d.personaVisible = state_.desiredPersona;
    d.reason = std::move(reason);
    fence({});
    pending_ = d;
    state_.desired.clear();
    state_.pending = d.decision;
    state_.pendingTarget.clear();
    return d;
}

Decision Reference::decide(const Intent& intent) {
    Decision d;
    d.request = intent.request;
    d.epoch = state_.epoch;
    d.kind = intent.kind;
    d.personaVisible = state_.desiredPersona;
    auto deny = [&](std::string reason) {
        d.decision = ++sequence_;
        d.status = DecisionStatus::Denied;
        d.reason = reason;
        state_.status = std::move(reason);
        return d;
    };

    if (intent.epoch != state_.epoch) return deny("foreign experience session");

    switch (intent.kind) {
    case IntentKind::Home:
        return home(intent.request, {});
    case IntentKind::Persona:
        // A layout intent, independent of the selected presentation: it neither
        // fences a pending selection nor stops anything, and grants no capture.
        d.decision = ++sequence_;
        d.personaVisible = intent.personaVisible;
        d.mode = state_.applied.empty() ? Mode::Home : Mode::Full;
        d.target = state_.applied;
        persona_ = d;
        state_.pendingPersona = d.decision;
        state_.desiredPersona = intent.personaVisible;
        return d;
    case IntentKind::Select:
        break;
    }

    const Presentation* p = nullptr;
    const Feature* f = owner(intent.target, &p);
    if (!f) return deny("unknown presentation");
    if (f->eligibility == Eligibility::Disabled) return deny(f->id + " is disabled");
    if (f->eligibility == Eligibility::Failed)
        return deny(f->id + " has failed" + (f->reason.empty() ? "" : ": " + f->reason));
    if (p->kind != "full" && p->kind != "external")
        return deny(p->kind + " is not a selectable presentation");
    if (state_.appliedValid && intent.target == state_.applied && !pending_) {
        d.decision = ++sequence_;
        d.target = intent.target;
        d.feature = f->id;
        d.generation = f->generation;
        d.mode = p->kind == "external" ? Mode::External : Mode::Full;
        d.reason = "already applied";
        d.status = DecisionStatus::Denied;
        return d;
    }
    fence({});
    d.decision = ++sequence_;
    d.target = intent.target;
    d.feature = f->id;
    d.generation = f->generation;
    d.mode = p->kind == "external" ? Mode::External : Mode::Full;
    pending_ = d;
    state_.desired = d.target;
    state_.pending = d.decision;
    state_.pendingTarget = d.target;
    state_.status.clear();
    return d;
}

Decision Reference::submit(const Intent& intent) {
    const auto d = decide(intent);
    publish(d);
    changed();
    return d;
}

void Reference::feedback(const Feedback& fb) {
    const bool persona = persona_ && fb.decision == persona_->decision;
    const auto& expected = persona ? persona_ : pending_;
    // Each decision acknowledges only what it controls. A persona change may
    // complete while an independent presentation changes underneath it.
    if (!expected || fb.epoch != expected->epoch || fb.decision != expected->decision ||
        fb.generation != expected->generation ||
        (fb.outcome == Outcome::Applied &&
         (!fb.layoutRevision || (persona ? fb.personaVisible != expected->personaVisible
                                         : fb.presentation != expected->target)))) {
        ++state_.ignored;
        changed();
        return;
    }
    if (fb.outcome == Outcome::Applied)
        state_.layoutRevision = std::max(state_.layoutRevision, fb.layoutRevision);
    if (persona) {
        persona_.reset();
        state_.pendingPersona.reset();
        if (fb.outcome == Outcome::Applied) state_.appliedPersona = fb.personaVisible;
        else {
            state_.desiredPersona = state_.appliedPersona;
            state_.status = fb.reason.empty() ? "layout failed" : fb.reason;
        }
        changed();
        return;
    }
    const auto d = *pending_;
    pending_.reset();
    state_.pending.reset();
    state_.pendingTarget.clear();
    if (fb.outcome == Outcome::Applied) {
        state_.appliedValid = true;
        state_.applied = *fb.presentation;
        state_.desired = state_.applied;
        appliedFeature_ = d.feature;
        appliedGeneration_ = d.generation;
        state_.activity = d.feature.empty() ? std::string() : "activity:" + d.feature;
        if (!state_.activity.empty() &&
            std::find(state_.activities.begin(), state_.activities.end(), state_.activity) == state_.activities.end())
            state_.activities.push_back(state_.activity);
        state_.status = d.reason;
        changed();
        return;
    }
    // A failed Home cannot confirm a fallback or start an unbounded retry.
    state_.status = fb.reason.empty() ? "presentation failed" : fb.reason;
    state_.desired = state_.appliedValid ? state_.applied : std::string();
    changed();
}

void Reference::registry(const RegistryInput& input) {
    if (input.revision <= registry_.revision) return;
    const auto previous = std::move(registry_);
    registry_ = input;
    bool dirty = false;
    // Activities of features that went away end; Home alone never ends one.
    auto& acts = state_.activities;
    const auto before = acts.size();
    acts.erase(std::remove_if(acts.begin(), acts.end(), [&](const std::string& a) {
                   const auto* f = feature(a.substr(9));
                   if (!f || f->eligibility != Eligibility::Eligible) return true;
                   return std::any_of(previous.features.begin(), previous.features.end(),
                                      [&](const Feature& old) {
                                          return old.id == f->id && old.generation != f->generation;
                                      });
               }), acts.end());
    dirty |= acts.size() != before;

    if (pending_ && pending_->kind == IntentKind::Select) {
        const auto* f = feature(pending_->feature);
        if (!f || owner(pending_->target) != f || f->generation != pending_->generation ||
            f->eligibility != Eligibility::Eligible) {
            fence(pending_->feature + (f ? (f->reason.empty() ? " is unavailable" : ": " + f->reason) : " was removed"));
            dirty = true;
        }
    }
    if (!appliedFeature_.empty()) {
        const auto* f = feature(appliedFeature_);
        if (!f || owner(state_.applied) != f || f->generation != appliedGeneration_ ||
            f->eligibility != Eligibility::Eligible) {
            const auto why = appliedFeature_ + (f ? (f->reason.empty() ? " is unavailable" : ": " + f->reason) : " was removed");
            appliedFeature_.clear();
            state_.appliedValid = false;
            state_.activity.clear();
            const auto h = home(0, why);  // fences any pending selection too
            state_.status = why;
            publish(h);
            dirty = true;
        }
    }
    if (dirty) changed();
}

// Observed audio. A delta older than what was seen in the same AUD epoch is
// stale and ignored; a snapshot (or a new epoch) replaces everything.
void Reference::audio(const AudioObservation& o) {
    if (!o.snapshot && o.epoch == state_.audioEpoch && o.revision <= state_.audioRevision) return;
    std::vector<std::string> audible;
    for (const auto& s : o.streams)
        // The activity is named after the application that registered with AUD.
        // Right for the fixtures; once a feature backend registers itself, the
        // mapping comes from the feature's manifest, not from this name.
        if (s.audible) audible.push_back("activity:" + s.feature);
    std::sort(audible.begin(), audible.end());
    state_.audioEpoch = o.epoch;
    state_.audioRevision = o.revision;
    if (audible == state_.audible) return;  // correlation advanced, nothing to publish
    state_.audible = std::move(audible);
    changed();
}

}  // namespace ivx::experience
