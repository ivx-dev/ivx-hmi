#include "Reference.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <random>
#include <utility>

namespace ivx::experience {

Reference::Reference(Clock clock) : clock_(std::move(clock)) {
    if (!clock_)
        clock_ = [] {
            using namespace std::chrono;
            return uint64_t(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
        };
    // A replacement writer starts a new session, in this process or after its restart: Nina's claims outlive it.
    static std::atomic<uint64_t> sessions{uint64_t(std::random_device{}()) << 20};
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
    std::vector<OpenCard> stack;
    for (auto& e : open_) {
        e.card.up = e.card.feature == up_;
        stack.push_back(e.card);
    }
    const bool settings = state_.appliedValid && state_.applied == "settings";
    if (stack != state_.stack || settings != state_.settings) {
        state_.stack = std::move(stack);
        state_.settings = settings;
        ++state_.record;
    }
    state_.dials = state_.call || blind_ ? Dials::None : settings ? Dials::Settings : up_.empty() ? Dials::Home : Dials::Card;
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
    effect_ = {};
    state_.desired.clear();
    state_.pending = d.decision;
    state_.pendingTarget.clear();
    return d;
}

Decision Reference::persona(uint64_t request, bool visible) {
    Decision d;
    d.decision = ++sequence_;
    d.request = request;
    d.epoch = state_.epoch;
    d.kind = IntentKind::Persona;
    d.personaVisible = visible;
    d.mode = state_.applied.empty() ? Mode::Home : Mode::Full;
    d.target = state_.applied;
    persona_ = d;
    state_.pendingPersona = d.decision;
    state_.desiredPersona = visible;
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
    if (intent.record && *intent.record != state_.record && intent.kind != IntentKind::Persona)
        return deny("the screen has changed");
    if (blind_) return deny("the screen is not there yet");

    switch (intent.kind) {
    case IntentKind::Home:
        return home(intent.request, {});
    case IntentKind::Next:
    case IntentKind::Previous:
        if (open_.empty()) return deny("no card is open");
        return step(intent, intent.kind == IntentKind::Next);
    case IntentKind::Dock:
        if (up_.empty()) return deny("no card is up");
        return home(intent.request, {});
    case IntentKind::Close: {
        if (intent.target.empty() && state_.settings) {
            const auto e = open(before_);
            const auto* f = feature(before_);
            const Presentation* p = nullptr;
            if (e != open_.end() && f && owner(e->card.presentation, &p) == f)
                return bring(*f, *p, intent.request, {Effect::Switched, {}});
            return home(intent.request, {});
        }
        const auto* f = intent.target.empty() ? feature(up_) : owner(intent.target);
        const auto e = f ? open(f->id) : open_.end();
        if (e == open_.end()) return deny("no such card is open");
        if (f->id == up_) {
            d = home(intent.request, {});
            effect_.close = up_;
            return d;
        }
        if (pending_ && pending_->feature == f->id) fence({});
        open_.erase(e);
        d.decision = ++sequence_;
        d.feature = f->id;
        d.status = DecisionStatus::Done;
        return d;
    }
    case IntentKind::Settings:
        if (!intent.target.empty() && !feature(intent.target)) return deny("unknown plugin");
        fence({});
        effect_ = {};
        d.decision = ++sequence_;
        d.target = "settings";
        d.section = intent.target;
        d.mode = Mode::Settings;
        pending_ = d;
        state_.desired = state_.pendingTarget = d.target;
        state_.pending = d.decision;
        state_.status.clear();
        return d;
    case IntentKind::Persona:
        // A layout intent, independent of the selected presentation: it neither
        // fences a pending selection nor stops anything, and grants no capture.
        return persona(intent.request, intent.personaVisible);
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
    const bool switched = intent.origin == "glyph" || intent.origin == "encoder";
    if (state_.appliedValid && intent.target == state_.applied && !pending_) {
        used_ = clock_();
        if (const auto e = open(f->id); e != open_.end() && !switched) e->card.nina = false;  // they asked for it
        d.decision = ++sequence_;
        d.target = intent.target;
        d.feature = f->id;
        d.generation = f->generation;
        d.mode = p->kind == "external" ? Mode::External : Mode::Full;
        d.reason = "already applied";
        d.status = DecisionStatus::Denied;
        return d;
    }
    return bring(*f, *p, intent.request, {switched ? Effect::Switched : Effect::Open, {}});
}

Decision Reference::bring(const Feature& f, const Presentation& p, uint64_t request, Effect effect) {
    fence({});
    Decision d;
    d.decision = ++sequence_;
    d.request = request;
    d.epoch = state_.epoch;
    d.kind = IntentKind::Select;
    d.personaVisible = state_.desiredPersona;
    d.target = p.id;
    d.feature = f.id;
    d.generation = f.generation;
    d.mode = p.kind == "external" ? Mode::External : Mode::Full;
    pending_ = d;
    effect_ = std::move(effect);
    state_.desired = d.target;
    state_.pending = d.decision;
    state_.pendingTarget = d.target;
    state_.status.clear();
    return d;
}

// Home stands before the first of the open cards and after the last. Two quick turns are two steps: the second is
// counted from where the first one goes.
Decision Reference::step(const Intent& intent, bool forward) {
    const auto& at = pending_ ? pending_->feature : up_;
    const size_t n = open_.size() + 1, i = at.empty() ? 0 : size_t(open(at) - open_.begin()) + 1;
    const size_t to = (i % n + (forward ? 1 : n - 1)) % n;
    if (!to) return home(intent.request, {});
    const auto& card = open_[to - 1].card;
    const Presentation* p = nullptr;
    const auto* f = owner(card.presentation, &p);
    return bring(*f, *p, intent.request, {Effect::Switched, {}});
}

// ---- The record of the open cards.

Reference::Entries::iterator Reference::open(const std::string& id) {
    return std::find_if(open_.begin(), open_.end(), [&](const Entry& e) { return e.card.feature == id; });
}

std::optional<bool> Reference::goes(const std::string& id) const {
    const auto it = goes_.find(id);
    return it == goes_.end() ? std::nullopt : std::optional<bool>(it->second);
}

void Reference::put(const Feature& f, const std::string& presentation, const Effect& effect, bool up) {
    auto e = open(f.id);
    const bool fresh = e == open_.end();
    if (fresh || effect.how == Effect::Claimed) {  // her answer is the newest again, as in Live
        Entry entry = fresh ? Entry{} : *e;
        if (!fresh) open_.erase(e);
        e = open_.insert(open_.begin(), entry);
    }
    e->card.feature = f.id;
    e->card.presentation = presentation;
    if (fresh || effect.how != Effect::Switched) e->card.nina = effect.how == Effect::Claimed;
    e->went |= goes(f.id).value_or(false);
    e->left = clock_();
    if (up) up_ = f.id;
    while (open_.size() > Glyphs) {
        auto oldest = open_.end();
        for (auto i = open_.begin(); i != open_.end(); ++i)
            if (i->card.feature != up_ && i->card.feature != f.id && (oldest == open_.end() || i->left <= oldest->left)) oldest = i;
        open_.erase(oldest);
    }
}

// The card is no longer up. What had gone on and has ended leaves no glyph.
void Reference::docked(const std::string& id) {
    const auto e = open(id);
    if (e == open_.end()) return;
    e->left = clock_();
    if (e->went && goes(id) == false) open_.erase(e);
}

// Plugins that were removed, switched off or given up are not open.
void Reference::trim() {
    open_.erase(std::remove_if(open_.begin(), open_.end(), [&](const Entry& e) {
                    const auto* f = feature(e.card.feature);
                    return !f || f->eligibility != Eligibility::Eligible || owner(e.card.presentation) != f;
                }), open_.end());
    for (auto i = goes_.begin(); i != goes_.end();) i = feature(i->first) ? std::next(i) : goes_.erase(i);
}

void Reference::active(const std::string& id, std::optional<bool> goesOn) {
    if (!feature(id) || goes(id) == goesOn) return;
    if (goesOn) goes_[id] = *goesOn;
    else goes_.erase(id);
    const auto e = open(id);
    if (e == open_.end()) return;
    e->went |= goesOn.value_or(false);
    if (id == up_ || !e->went || goesOn != false) return;
    open_.erase(e);
    changed();
}

Decision Reference::claim(const Claim& c) {
    Decision d;
    d.decision = ++sequence_;
    d.epoch = state_.epoch;
    d.kind = IntentKind::Select;
    d.feature = c.feature;
    d.personaVisible = state_.desiredPersona;
    d.status = DecisionStatus::Denied;
    const auto deny = [&](std::string why) {
        d.reason = std::move(why);
        publish(d);
        return d;
    };
    if (c.epoch != state_.epoch) return deny("foreign experience session");
    auto held = std::find_if(claims_.begin(), claims_.end(), [&](const Held& h) { return h.id == c.id; });
    if (held != claims_.end() && (held->ended || c.number < held->number || (c.number == held->number && !c.ended)))
        return deny("an old claim");
    if (held != claims_.end()) claims_.erase(held);
    claims_.push_back({c.id, c.number, c.ended});
    if (claims_.size() > 64) claims_.erase(claims_.begin());
    if (c.ended) {
        d.status = DecisionStatus::Done;
        publish(d);
        return d;
    }
    const auto* f = feature(c.feature);
    if (!f || f->eligibility != Eligibility::Eligible) return deny(c.feature + " is unavailable");
    const auto p = std::find_if(f->presentations.begin(), f->presentations.end(), [](const Presentation& p) { return p.kind == "full"; });
    if (p == f->presentations.end()) return deny(c.feature + " has nothing to show");
    const Effect effect{Effect::Claimed, {}};
    const bool settings = pending_ ? pending_->mode == Mode::Settings : state_.settings;
    if (blind_ || state_.call || settings || (up_ == f->id && !pending_)) {  // a call and settings come first: her card is a glyph
        put(*f, p->id, effect, false);
        used_ = up_ == f->id ? clock_() : used_;
        d.target = p->id;
        d.status = DecisionStatus::Done;
    } else {
        d = bring(*f, *p, 0, effect);
    }
    publish(d);
    changed();
    return d;
}

void Reference::use(const std::string& id) {
    if (!id.empty() && id == up_) used_ = clock_();
}

void Reference::call(bool hasScreen) {
    if (state_.call == hasScreen) return;
    state_.call = hasScreen;
    changed();
}

void Reference::car(Car state) {
    if (state_.car == state) return;
    state_.car = state;
    state_.text = state == Car::Parked;
    changed();
}

void Reference::shown(bool there) {
    if (there) {
        if (!blind_) shown(false);  // it was not missed: the one before is gone all the same
        publish(home(0, {}));
        publish(persona(0, state_.desiredPersona));
        return changed();
    }
    if (blind_ && !pending_) return;
    blind_ = true;
    fence({});
    persona_.reset();
    state_.pendingPersona.reset();
    state_.appliedValid = state_.appliedPersona = false;
    state_.desired.clear();
    state_.activity.clear();
    appliedFeature_.clear();
    docked(std::exchange(up_, std::string()));
    ++state_.record;  // what was asked of the screen before is asked of nothing
    changed();
}

void Reference::tick() {
    const auto now = clock_();
    const auto before = open_.size();
    open_.erase(std::remove_if(open_.begin(), open_.end(), [&](const Entry& e) {
                    return e.card.feature != up_ && !e.went && now - e.left >= AnswersGlyphMs;
                }), open_.end());
    bool dirty = open_.size() != before;
    const auto e = open(up_);
    if (!pending_ && e != open_.end() && now - used_ >= (e->card.nina ? NinasCardMs : PersonsCardMs)) {
        publish(home(0, {}));
        dirty = true;
    }
    if (dirty) changed();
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
        blind_ = false;
        state_.applied = *fb.presentation;
        state_.desired = state_.applied;
        const auto was = std::exchange(up_, std::string());
        if (d.mode == Mode::Settings && !state_.settings) before_ = was;  // not from one card there to another
        if (const auto e = open(was); e != open_.end()) e->left = clock_();
        const auto* f = d.feature.empty() ? nullptr : feature(d.feature);
        if (f) put(*f, d.target, effect_, true);
        used_ = clock_();
        if (was != up_) docked(was);
        if (const auto e = open(effect_.close); e != open_.end()) open_.erase(e);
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
    used_ = clock_();  // a card whose time was over is not sent home again at once
    // A failed Home cannot confirm a fallback or start an unbounded retry.
    state_.status = fb.reason.empty() ? "presentation failed" : fb.reason;
    state_.desired = state_.appliedValid ? state_.applied : std::string();
    changed();
}

void Reference::registry(const RegistryInput& input) {
    if (input.revision <= registry_.revision) return;
    const auto previous = std::move(registry_);
    registry_ = input;
    const auto open = open_.size();
    trim();
    bool dirty = open_.size() != open;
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
            docked(std::exchange(up_, std::string()));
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
