#include "Pane.h"

#include "rules/Rules.h"

#include <algorithm>
#include <map>
#include <utility>

namespace ivx::experience {

namespace {
bool has(const Rules::Atoms& atoms, const char* atom) { return std::find(atoms.begin(), atoms.end(), atom) != atoms.end(); }
// "shows(p1,beside)": what is between the brackets, at the first comma. Empty: there is none with this name.
std::pair<std::string, std::string> within(const Rules::Atoms& atoms, const std::string& name) {
    for (const auto& a : atoms) {
        if (a.rfind(name + "(", 0) != 0) continue;
        const auto in = a.substr(name.size() + 1, a.size() - name.size() - 2);
        const auto comma = in.find(',');
        return {in.substr(0, comma), comma == std::string::npos ? "" : in.substr(comma + 1)};
    }
    return {};
}
}  // namespace

struct Pane::State {
    struct Known {
        PaneApp app;
        std::string name;  // in the rules: an identity has signs that no name there has
    };
    Rules rules;
    Sink sink;
    Clock clock;
    const double seconds;
    std::map<std::string, Known> apps;
    size_t names = 0;
    Car car = Car::Unknown;
    bool call = false;
    std::string up;
    double attention = 0;           // the last of what turned them to the middle
    std::optional<double> stepped;  // the last step of theirs

    std::string carIs() const {
        switch (car) {
        case Car::Parked: return "car_is(parked)";
        case Car::Ready: return "car_is(ready)";
        case Car::Driving: return "car_is(driving)";
        case Car::Unknown: break;
        }
        return "car_is(not_known)";
    }
    Rules::Answer ask(const std::string& request, Rules::Atoms readings = {}) {
        readings.push_back(call ? "call" : "no_call");
        const bool before = has(rules.state(), "attending");
        auto a = rules.ask(request, readings);
        if (!before && has(rules.state(), "attending")) attention = clock();  // navigation's "not now" too
        return a;
    }
    Rules::Atoms about(const Known& k) const {
        return {(k.app.able ? "able(" : "unable(") + k.name + ")", std::string("kind_is(") + (k.app.returns ? "returns)" : "stays)"),
                std::string("sight_is(") + (k.app.parkedOnly ? "parked_only)" : k.app.givesWay ? "gives_way)" : "anytime)"),
                std::string("rank_is(") + (k.app.priority == 1 ? "first)" : k.app.priority == 2 ? "second)" : "unranked)")};
    }
    std::string occupant() const { return identity(within(rules.state(), "pane").first); }
    std::string identity(const std::string& name) const {
        for (const auto& [id, k] : apps) if (k.name == name) return id;
        return {};
    }
};

Pane::Pane(const std::string& rules, Sink sink, Clock clock, double seconds)
    : s_(new State{Rules(rules), std::move(sink), std::move(clock), seconds, {}, 0, Car::Unknown, false, {}, 0, {}}) {
    s_->rules.put({"+front(home)", "+pane_none", "+not_attending"});
}
Pane::~Pane() = default;

// Asks what is shown and says it, if it is another answer. Only the way back to what is wanted waits, until the person
// has had their size for a while: a card that has their attention is their doing too, and the other causes do not wait.
void Pane::look(bool person, const std::string& middle) {
    const auto a = s_->ask("pane_asked", {s_->carIs()});
    PaneAnswer now;
    if (const auto [name, size] = within(a.said, "shows"); !name.empty()) {
        now.feature = s_->identity(name);
        now.size = size == "over" ? 2 : size == "beside" ? 1 : 0;
        now.why = within(a.said, "why").first;
        now.now = now.why == "barred" || now.why == "in_call";
    }
    now.middle = middle;
    const bool same = now.feature == said_.feature;
    if (same && now.size == said_.size && (!now.now || said_.now)) return;
    if (same && !person && now.why == "wanted" && s_->stepped && s_->clock() < *s_->stepped + s_->seconds) return;  // tick asks again
    said_ = now;
    s_->sink(now);
}

void Pane::apps(const std::vector<PaneApp>& apps) {
    std::map<std::string, State::Known> next;
    for (const auto& app : apps) {
        const auto was = s_->apps.find(app.id);
        const bool known = was != s_->apps.end();
        next[app.id] = {app, known ? was->second.name : "p" + std::to_string(++s_->names)};
        if (!known) s_->rules.arrives(next[app.id].name);
    }
    const auto occupant = s_->occupant();
    for (const auto& [id, k] : s_->apps) {
        const auto now = next.find(id);
        if (id == occupant && (now == next.end() || !now->second.app.able)) s_->ask("gone(" + k.name + ")");
        if (now == next.end()) s_->rules.leaves(k.name);
    }
    s_->apps = std::move(next);
    look(false);
}

void Pane::car(Car state) {
    s_->car = state;
    look(false);
}

void Pane::call(bool hasScreen) {
    s_->call = hasScreen;
    look(false);
}

void Pane::turned() {
    s_->attention = s_->clock();
    s_->ask("turned");
    look(false);
}

// A card that came up in the middle has their attention; one that is closed has lost it. Put away to its glyph, it is
// Home they are at: that ends with the clock.
void Pane::middle(const std::string& up, const std::vector<std::string>& open) {
    const auto before = std::exchange(s_->up, up);
    if (up == before) return;
    if (!up.empty()) return turned();
    if (std::find(open.begin(), open.end(), before) != open.end()) {
        s_->ask("view_left");
        return look(false);
    }
    s_->ask("turned_back");
    look(false);
}

void Pane::opened() {
    s_->attention = s_->clock();
    s_->ask("view_opened");
    look(false);
}

void Pane::tick() {
    const bool there = has(s_->rules.state(), "attending") || has(s_->rules.state(), "opened");
    const bool room = said_.why == "room" && !s_->up.empty();  // folded away for a view that is up: that has no clock
    if (there && !room && s_->clock() >= s_->attention + s_->seconds) s_->ask("turned_back");
    look(false);
}

Pane::Where Pane::ask(const std::string& feature) {
    const auto k = s_->apps.find(feature);
    if (k == s_->apps.end()) return Where::Denied;
    auto with = s_->about(k->second);
    with.push_back(s_->carIs());
    const auto a = s_->ask("ask_pane(" + k->second.name + ")", with);
    if (a.denied) return Where::Denied;
    if (!within(a.said, "in_middle").first.empty()) {
        turned();
        return Where::Middle;
    }
    s_->stepped = s_->clock();
    look(true, s_->identity(within(a.said, "to_middle").first));
    return Where::Pane;
}

bool Pane::step(int by) { return take(by > 0 ? "step(larger)" : "step(smaller)"); }
bool Pane::hide() { return take("step(hide)"); }

bool Pane::take(const char* step) {
    if (!has(s_->ask(step, {s_->carIs()}).said, "moved")) return false;
    s_->stepped = s_->clock();
    look(true);
    return true;
}

bool Pane::close() {
    const auto k = s_->apps.find(s_->occupant());
    if (k == s_->apps.end()) return false;
    s_->ask("close(" + k->second.name + ")");
    look(true);
    return true;
}

Pane::Where Pane::claim(const std::string& feature) {
    const auto k = s_->apps.find(feature);
    if (k == s_->apps.end() || (k->second.app.parkedOnly && s_->car != Car::Parked)) return Where::Denied;
    auto with = s_->about(k->second);
    with.push_back("not_at_settings");
    const auto before = s_->rules.snapshot();
    const auto a = s_->ask("claim_pane(" + k->second.name + ")", with);
    const bool denied = a.denied;
    if (s_->occupant() != feature) {
        s_->rules.restore(before);  // the middle's cards are not kept here
        return denied ? Where::Denied : Where::Middle;
    }
    if (denied) return Where::Denied;
    look(false, said_.size ? s_->identity(within(a.said, "to_middle").first) : std::string());  // one that was not seen opens nothing
    return Where::Pane;
}

}  // namespace ivx::experience
