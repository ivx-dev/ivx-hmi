#include "Capture.h"

#include <utility>

namespace ivx::audio {

Capture::Capture(CaptureConfig config, Microphone& microphone, const Clock& clock, Sink sink, std::optional<Kept> kept)
    : config_(std::move(config)), microphone_(microphone), clock_(clock), sink_(std::move(sink)) {
    activated_ = kept ? kept->activated : config_.standing;
    if (kept) asleep_ = kept->asleep;
    state_.muted = kept && kept->muted;
    if (state_.muted) { activated_.clear(); asleep_.clear(); }
    state_.activated = activated_;
    microphone_.closeAll();
}

Refusal Capture::may(const std::string& app, Purpose purpose, const std::string& call) const {
    const auto known = config_.allowed.find(app);
    if (known == config_.allowed.end()) return Refusal::UnknownApp;
    if (!known->second.count(purpose) || (purpose == Purpose::BargeIn && !config_.bargeIn)) return Refusal::NotAllowed;
    if (!ready_) return Refusal::NotReady;
    if (!state_.device) return Refusal::NoDevice;
    if (state_.muted) return Refusal::Muted;
    if (purpose == Purpose::Call) return phase_ == CallPhase::Active && !call.empty() && call == call_ ? Refusal::None : Refusal::NoCall;
    if (phase_ != CallPhase::None) return Refusal::InCall;
    if (!activated_.count(app) && !(purpose == Purpose::Wake && asleep_.count(app))) return Refusal::NotActivated;
    return Refusal::None;
}

Refusal Capture::activated(const std::string& app) {
    if (!config_.allowed.count(app)) return Refusal::UnknownApp;
    if (!state_.device) return Refusal::NoDevice;
    if (state_.muted) return Refusal::Muted;
    if (phase_ != CallPhase::None) return Refusal::InCall;
    activated_.insert(app);
    asleep_.erase(app);
    advance();
    return Refusal::None;
}

Capture::Answer Capture::request(const std::string& app, Purpose purpose, const std::string& call) {
    if (const auto why = may(app, purpose, call); why != Refusal::None) return {0, why};
    for (const auto& [id, r] : routes_) {
        const bool wanted = r.at != Route::Closing && r.at != Route::Stuck;
        if (r.app == app && r.purpose == purpose && wanted) return {id, Refusal::None};
        // One assistant hears at a time, and the other's route has closed before it is another's.
        if (purpose != Purpose::Call && r.app != app) return {0, Refusal::InUse};
    }
    const auto id = ++last_;
    routes_[id] = {app, purpose, Route::Waiting, clock_.now()};
    advance();
    return {id, Refusal::None};
}

void Capture::end(RouteId id, Refusal why) {
    const auto it = routes_.find(id);
    if (it == routes_.end() || it->second.at == Route::Closing || it->second.at == Route::Stuck) return;
    auto& r = it->second;
    const CaptureEvent e{CaptureEvent::Ended, id, r.app, r.purpose, why};
    if (r.at == Route::Waiting) {
        routes_.erase(it);
    } else {
        r.at = Route::Closing;
        r.since = clock_.now();
        microphone_.close(id);
    }
    if (sink_) sink_(e);
}

void Capture::take(Refusal why, bool callToo) {
    if (why == Refusal::TakenByCall)
        for (const auto& app : activated_) { if (config_.standing.count(app)) asleep_.insert(app); }
    else asleep_.clear();
    activated_.clear();
    std::vector<RouteId> all;
    for (const auto& [id, r] : routes_) if (callToo || r.purpose != Purpose::Call) all.push_back(id);
    for (const auto id : all) end(id, why);
}

void Capture::release(const std::string& app, RouteId route) {
    const auto it = routes_.find(route);
    if (it != routes_.end() && it->second.app == app) end(route, Refusal::Released);
    advance();
}

void Capture::gone(const std::string& app) {
    if (!config_.standing.count(app)) activated_.erase(app);  // asleep_ has standing ones only
    std::vector<RouteId> its;
    for (const auto& [id, r] : routes_) if (r.app == app) its.push_back(id);
    for (const auto id : its) end(id, Refusal::OwnerGone);
    advance();
}

void Capture::call(CallPhase phase, const std::string& id, bool ended) {
    if (phase == phase_ && id == call_) return;
    const bool was = phase_ != CallPhase::None;
    const bool another = id != call_ || phase != CallPhase::Active;
    phase_ = phase;
    call_ = phase == CallPhase::None ? std::string() : id;
    if (phase != CallPhase::None) take(Refusal::TakenByCall, another);  // before the first ring is over
    else {
        std::vector<RouteId> its;
        for (const auto& [route, r] : routes_) if (r.purpose == Purpose::Call) its.push_back(route);
        for (const auto route : its) end(route, Refusal::NoCall);
        if (!ended) asleep_.clear();
        if (was && !state_.muted && sink_)
            for (const auto& app : asleep_) sink_({CaptureEvent::CallOver, 0, app, Purpose::Wake, Refusal::None});
    }
    advance();
}

void Capture::mute(bool on) {
    state_.muted = on;
    if (on) take(Refusal::TakenByMute, true);
    advance();
}

void Capture::device(bool there) {
    state_.device = there;
    if (!there) take(Refusal::DeviceGone, true);
    advance();
}

void Capture::lost() {
    ready_ = false;
    state_.device = false;  // nobody has unplugged it: nothing is taken
    for (const auto& [id, r] : std::exchange(routes_, {}))
        if (r.at != Route::Closing && r.at != Route::Stuck && sink_) sink_({CaptureEvent::Ended, id, r.app, r.purpose, Refusal::Failed});
    microphone_.closeAll();
    advance();
}

void Capture::opened(RouteId id) {
    const auto it = routes_.find(id);
    if (it == routes_.end()) return microphone_.close(id);  // it came after we had done with it
    auto& r = it->second;
    if (r.at == Route::Closing || r.at == Route::Stuck) return microphone_.close(id);
    if (r.at != Route::Opening) return;
    r.at = Route::Open;
    const CaptureEvent e{CaptureEvent::Granted, id, r.app, r.purpose, Refusal::None};
    advance();
    if (sink_) sink_(e);
}

void Capture::closed(RouteId id) {
    const auto it = routes_.find(id);
    if (it == routes_.end()) return;
    const auto r = it->second;
    if (r.at == Route::Waiting) return;
    routes_.erase(it);
    const bool unasked = r.at == Route::Opening || r.at == Route::Open;  // it did not open, or was cut off
    if (unasked && sink_) sink_({CaptureEvent::Ended, id, r.app, r.purpose, Refusal::Failed});
    advance();
}

void Capture::allClosed() {
    ready_ = true;
    advance();
}

void Capture::tick() {
    const auto now = clock_.now();
    std::vector<RouteId> late;
    for (auto& [id, r] : routes_) {
        if (now - r.since <= config_.confirm) continue;
        if (r.at == Route::Opening) late.push_back(id);
        if (r.at == Route::Closing) r.at = Route::Stuck;
    }
    for (const auto id : late) end(id, Refusal::Failed);
    advance();
}

void Capture::advance() {
    std::vector<RouteId> now;
    for (auto& [id, r] : routes_) {
        if (r.at != Route::Waiting) continue;
        bool alone = true;
        for (const auto& [other, o] : routes_) alone &= other == id || o.at == Route::Waiting || (r.purpose != Purpose::Call && o.app == r.app);
        if (alone) now.push_back(id);
    }
    for (const auto id : now) {
        routes_[id].at = Route::Opening;
        routes_[id].since = clock_.now();
        microphone_.open(id, routes_[id].app);
    }
    state_.hearing.clear();
    state_.activated = activated_;
    state_.stuck = false;
    for (const auto& [id, r] : routes_) {
        if (r.at == Route::Open || r.at == Route::Closing || r.at == Route::Stuck) state_.hearing.insert(r.app);
        state_.stuck |= r.at == Route::Stuck;
    }
}

}  // namespace ivx::audio
