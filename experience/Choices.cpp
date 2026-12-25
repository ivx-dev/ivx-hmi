#include "Choices.h"

#include <algorithm>
#include <set>
#include <utility>

namespace ivx::experience {
namespace {
Admission no(const std::string& choice, const std::string& option, std::string why) { return {false, choice, option, std::move(why)}; }
std::string key(const Choice& c) { return c.owner + "/" + c.id; }
}  // namespace

Choices::Choices(uint64_t epoch, Clock clock, Chosen chosen) : epoch_(epoch), clock_(std::move(clock)), chosen_(std::move(chosen)) {}

void Choices::close() {
    if (!open_) return;
    closed_.push_back(key(*open_));
    if (closed_.size() > 64) closed_.erase(closed_.begin());
    open_.reset();
    marked_.clear();
    carried_.clear();
}

Admission Choices::offer(const Choice& c) {
    if (c.epoch != epoch_) return no(c.id, {}, "foreign experience session");
    if (c.id.empty() || c.owner.empty() || c.options.empty()) return no(c.id, {}, "nothing to choose");
    if (std::set<std::string>(c.options.begin(), c.options.end()).size() != c.options.size() || std::count(c.options.begin(), c.options.end(), ""))
        return no(c.id, {}, "two options of one name");
    if (clock_() >= c.until) return no(c.id, {}, "expired");
    if (!c.profile.empty() && c.profile != profile_) return no(c.id, {}, "another person's");
    tick();
    if (std::count(closed_.begin(), closed_.end(), key(c)) || (open_ && key(*open_) == key(c))) return no(c.id, {}, "offered before");
    if (open_ && open_->owner != c.owner) return no(c.id, {}, "another choice is open");
    close();
    open_ = c;
    marked_ = c.options.front();
    return {true, c.id, {}, {}};
}

Admission Choices::choose(const Pick& p) {
    if (p.epoch != epoch_) return no(p.choice, p.option, "foreign experience session");
    if (!open_ || open_->id != p.choice) return no(p.choice, p.option, "no such choice is open");
    if (over()) {
        tick();
        return no(p.choice, p.option, "expired");
    }
    if (!std::count(open_->options.begin(), open_->options.end(), p.option)) return no(p.choice, p.option, "no such option");
    if (open_->ownerAnswers && p.by == By::Voice) return no(p.choice, p.option, "its owner hears that itself");
    if (!carried_.empty()) return no(p.choice, p.option, "one is on its way");
    const auto choice = *open_;
    if (choice.ownerAnswers) {
        carried_ = p.option;
        if (chosen_) chosen_(choice, p);
        return {false, p.choice, p.option, {}, true};
    }
    close();  // before its owner hears it: what that does may bring another pick
    if (chosen_) chosen_(choice, p);
    return {true, p.choice, p.option, {}};
}

Admission Choices::answered(const std::string& owner, const std::string& choice, const std::string& option) {
    tick();
    if (!open_ || open_->id != choice || open_->owner != owner) return no(choice, option, "no such choice is open");
    if (!open_->ownerAnswers) return no(choice, option, "not its owner's to answer");
    if (!std::count(open_->options.begin(), open_->options.end(), option)) return no(choice, option, "no such option");
    close();
    return {true, choice, option, {}};
}

Admission Choices::refused(const std::string& owner, const std::string& choice, const std::string& option, const std::string& reason) {
    tick();
    if (!open_ || open_->id != choice || open_->owner != owner || option.empty() || carried_ != option) return no(choice, option, "nothing of that is on its way");
    carried_.clear();
    tick();
    return {false, choice, option, reason, true};
}

void Choices::mark(int step) {
    if (over()) return;
    const auto& all = open_->options;
    const auto at = std::find(all.begin(), all.end(), marked_) - all.begin();
    marked_ = all[size_t(std::clamp<long>(at + step, 0, long(all.size()) - 1))];
}

Admission Choices::press() {
    if (!open_) return no({}, {}, "no choice is open");
    return choose({open_->id, marked_, epoch_, By::Dial});
}

void Choices::profile(const std::string& id) {
    if (id == profile_) return;
    profile_ = id;
    if (open_ && !open_->profile.empty() && open_->profile != id) close();
}

void Choices::withdraw(const std::string& owner) {
    if (open_ && open_->owner == owner) close();
}

void Choices::tick() {
    if (open_ && ended()) close();
}

}  // namespace ivx::experience
