#include "Reference.h"
#include <algorithm>

namespace ivx::experience {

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
    ++state_.epoch;
    if (projections_) projections_(state_);
}

// A newer decision, removal, failure or generation change fences the pending
// one: its feedback will be ignored when (if) it arrives.
void Reference::fence(const std::string& why) {
    if (!pending_) return;
    pending_.reset();
    state_.pending.reset();
    state_.pendingTarget.clear();
    state_.desired = state_.applied;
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
    if (intent.target == state_.applied && !pending_) {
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
    if (persona_ && fb.decision == persona_->decision) {
        persona_.reset();
        if (fb.outcome == Outcome::Applied) state_.appliedPersona = fb.personaVisible;
        changed();
        return;
    }
    if (!pending_ || fb.decision != pending_->decision ||
        (pending_->kind == IntentKind::Select && fb.generation != pending_->generation)) {
        ++state_.ignored;  // late, fenced or foreign: never replayed
        changed();
        return;
    }
    const auto d = *pending_;
    pending_.reset();
    state_.pending.reset();
    state_.pendingTarget.clear();
    if (fb.outcome == Outcome::Applied) {
        state_.applied = fb.presentation;
        state_.desired = fb.presentation;
        appliedFeature_ = d.feature;
        appliedGeneration_ = d.generation;
        state_.activity = d.feature.empty() ? std::string() : "activity:" + d.feature;
        if (!state_.activity.empty() &&
            std::find(state_.activities.begin(), state_.activities.end(), state_.activity) == state_.activities.end())
            state_.activities.push_back(state_.activity);
        if (!d.reason.empty()) state_.status = d.reason;
        changed();
        return;
    }
    // Failed: keep a valid applied presentation, or select Home.
    state_.status = fb.reason.empty() ? "presentation failed" : fb.reason;
    state_.desired = state_.applied;
    const auto* f = appliedFeature_.empty() ? nullptr : feature(appliedFeature_);
    const bool valid = state_.applied.empty() ||
                       (f && f->eligibility == Eligibility::Eligible && f->generation == appliedGeneration_);
    if (!valid) {
        const auto h = home(0, state_.status);
        publish(h);
    }
    changed();
}

void Reference::registry(const RegistryInput& input) {
    registry_ = input;
    bool dirty = false;
    // Activities of features that went away end; Home alone never ends one.
    auto& acts = state_.activities;
    const auto before = acts.size();
    acts.erase(std::remove_if(acts.begin(), acts.end(), [&](const std::string& a) {
                   const auto* f = feature(a.substr(9));
                   return !f || f->eligibility != Eligibility::Eligible;
               }), acts.end());
    dirty |= acts.size() != before;

    if (pending_ && pending_->kind == IntentKind::Select) {
        const auto* f = feature(pending_->feature);
        if (!f || f->generation != pending_->generation || f->eligibility != Eligibility::Eligible) {
            fence(pending_->feature + (f ? (f->reason.empty() ? " is unavailable" : ": " + f->reason) : " was removed"));
            dirty = true;
        }
    }
    if (!appliedFeature_.empty()) {
        const auto* f = feature(appliedFeature_);
        if (!f || f->generation != appliedGeneration_ || f->eligibility != Eligibility::Eligible) {
            const auto why = appliedFeature_ + (f ? (f->reason.empty() ? " is unavailable" : ": " + f->reason) : " was removed");
            appliedFeature_.clear();
            state_.applied.clear();
            state_.activity.clear();
            const auto h = home(0, why);  // fences any pending selection too
            state_.status = why;
            publish(h);
            dirty = true;
        }
    }
    if (dirty) changed();
}

}  // namespace ivx::experience
