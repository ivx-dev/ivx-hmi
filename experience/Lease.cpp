#include "Lease.h"

#include <algorithm>
#include <utility>

namespace ivx::experience {

void Lease::done(const std::string& id) {
    done_[id] = ++ended_;
    if (done_.size() > 64)
        done_.erase(std::min_element(done_.begin(), done_.end(), [](const auto& a, const auto& b) { return a.second < b.second; }));
}

void Lease::end() {
    if (!lent_) return;
    done(lent_->id);
    lent_.reset();
}

void Lease::settle() {
    if (lent_ && (clock_() >= lent_->until || !has(lent_->bound))) end();
    const std::optional<Bound> bound = lent_ ? std::optional(lent_->bound) : native_ && has(*native_) ? native_ : std::nullopt;
    if (said_.bound == bound && said_.nina == lent_.has_value()) return;
    said_ = {bound, lent_.has_value(), said_.revision + 1};
}

void Lease::foreground(std::optional<Bound> native) {
    if (native == native_) return;
    native_ = std::move(native);
    settle();
}

void Lease::available(const std::string& capability, bool there) {
    there_[capability] = there;
    settle();
}

void Lease::lock(bool on) {
    locked_ = on;
    if (on) end();
    settle();
}

void Lease::turning(bool on) { turning_ = on; }

void Lease::call(bool on) {
    call_ = on;
    if (on) end();
    settle();
}

void Lease::profile(const std::string& id) {
    if (id == profile_) return;
    profile_ = id;
    end();
    locked_ = false;  // it was the other one's
    settle();
}

void Lease::session(const std::string& nina) {
    if (nina == session_) return;
    session_ = nina;
    end();
    settle();
}

Lease::Answer Lease::offer(const DialOffer& o) {
    settle();
    const auto no = [&](Lent lent, const char* why) { return Answer{lent, why, epoch_, 0}; };
    if (o.epoch != epoch_) return no(Lent::Denied, "foreign experience session");
    if (o.id.empty() || session_.empty() || o.session != session_) return no(Lent::Denied, "not her session now");
    if (o.profile != profile_) return no(Lent::Denied, "another person's");
    if (done_.count(o.id)) return no(Lent::Denied, "it is over");
    if (clock_() >= o.until) return no(Lent::Denied, "expired");
    if (!o.asked) return no(Lent::Denied, "nobody asked for it");
    if (locked_) return no(Lent::Denied, "the person keeps the dial");
    if (!has(o.bound)) return no(Lent::Denied, "not available");
    if (call_) return no(Lent::Deferred, "a call");
    if (turning_) return no(Lent::Deferred, "the dial is being turned");
    if (lent_ && lent_->id != o.id) end();  // her newer task takes the place of her older one
    const auto first = lent_ ? lent_->until : clock_() + longest_;  // the same offer once more is no longer time
    lent_ = o;
    lent_->until = std::min(o.until, first);
    settle();
    return {Lent::Granted, {}, epoch_, lent_->until};
}

void Lease::over(const std::string& id) {
    if (!lent_ || lent_->id != id) {
        if (!id.empty()) done(id);  // it was taken back before it came
        return;
    }
    end();
    settle();
}

Lease::Now Lease::now() {
    settle();
    return said_;
}

}  // namespace ivx::experience
