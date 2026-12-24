#include "Offer.h"

#include <algorithm>
#include <utility>

namespace ivx::experience {

void Offer::drop() {
    view_.reset();
    decided_.reset();
    face_.reset();
}

uint64_t Offer::connected() {
    drop();
    return line_ = ++lines_;
}

void Offer::lost() {
    drop();
    line_ = 0;
}

bool Offer::view(View v) {
    if (!current(v.of)) return false;
    if (view_ && view_->of.session == v.of.session && v.of.revision <= view_->of.revision) return false;
    view_ = std::move(v);
    face_.reset();
    return true;
}

bool Offer::decided(Decided d) {
    if (!current(d.of) || d.number <= number_) return false;
    number_ = d.number;
    decided_ = std::move(d);
    face_.reset();
    return true;
}

void Offer::revoked(const std::string& choice) {
    if (!decided_ || decided_->choice != choice) return;
    decided_.reset();
    face_.reset();
}

void Offer::profile(const std::string& id) {
    if (id == profile_) return;
    profile_ = id;
    drop();
}

void Offer::policy(uint64_t epoch) {
    if (epoch == policy_) return;
    policy_ = epoch;
    drop();
}

const Offer::Face* Offer::face() {
    const auto same = [&] {
        return std::equal(view_->options.begin(), view_->options.end(), decided_->options.begin(), decided_->options.end(),
                          [](const View::Option& o, const std::string& id) { return o.id == id; });
    };
    if (!view_ || !decided_ || !(view_->of == decided_->of) || clock_() >= decided_->until || !same()) {
        face_.reset();
        return nullptr;
    }
    if (!face_) face_ = Face{*view_, ++painted_};
    return &*face_;
}

std::optional<Pick> Offer::press(uint64_t painted, const std::string& option, By by) {
    const auto* on = face();
    if (!on || on->painted != painted || !std::count(decided_->options.begin(), decided_->options.end(), option)) return {};
    const Pick pick{decided_->choice, option, decided_->epoch, by};
    decided_.reset();
    face_.reset();
    return pick;
}

}  // namespace ivx::experience
