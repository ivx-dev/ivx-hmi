#include "Pane.h"

#include "rules/Rules.h"

#include <algorithm>
#include <map>
#include <set>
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
        long claim = 0;    // when it was opened, or asked for after it had been put away
    };
    Rules rules;
    Sink sink;
    Clock clock;
    const double seconds;
    std::map<std::string, Known> apps = {};
    size_t names = 0;
    Car car = Car::Unknown;
    bool call = false;
    std::string up = {};                    // the card that is up in the middle; empty: Home
    std::vector<std::string> open = {};     // all open ones
    std::string opening = {};               // a view that the person opened and that is not up yet
    std::pair<std::string, std::string> beside = {};  // an occupant that was called back, and the view that it is beside
    std::string back = {};                  // comes up by itself, and nobody turned to it
    std::set<std::string> full = {};        // the open views that would like all that is free
    long turn = 0, home = 0;                // an order, not a time
    std::map<std::string, long> turned = {};  // what was turned to, and when
    std::optional<double> attention = {};   // the last of what turned the person to the middle, until it is over
    bool at_home = false;                   // and it was Home
    std::optional<double> stepped = {};     // the last step of theirs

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
        return rules.ask(request, readings);
    }
    // The car, the attention and the room, as they are now.
    Rules::Atoms now() const {
        const auto& view = opening.empty() ? up : opening;  // the occupant's own is about to leave the middle
        const bool middle = attention && (at_home || (!view.empty() && view != occupant()));
        return {carIs(), middle ? "middle_turned" : "middle_quiet", room() ? "room_asked" : "no_room_asked"};
    }
    bool room() const {
        const auto& view = opening.empty() ? up : opening;
        const auto who = apps.find(occupant());
        if (who == apps.end() || !full.count(view) || beside == std::pair(who->first, view)) return false;
        const auto t = turned.find(view);
        return !opening.empty() || (t != turned.end() && t->second > who->second.claim);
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
    // Those that wait for the pane, the first in the order of the seat first.
    std::vector<std::string> waiting() const {
        std::vector<std::string> who;
        for (const auto& atom : rules.state())
            if (atom.rfind("waits(", 0) == 0) who.push_back(identity(within({atom}, "waits").first));
        const auto key = [&](const std::string& id) {
            const auto& k = apps.at(id);
            return std::make_pair(k.app.priority ? k.app.priority : 3, k.claim);
        };
        std::sort(who.begin(), who.end(), [&](const auto& a, const auto& b) { return key(a) < key(b); });
        return who;
    }
    bool barred(const Known& k) const { return k.app.parkedOnly && car != Car::Parked; }
    bool opened(const std::string& id) const { return std::find(open.begin(), open.end(), id) != open.end(); }

    // Each that waits is asked for: the pane may be free, or its picture may be shown again.
    void settle() {
        for (const auto& id : waiting()) {
            const auto who = apps.find(occupant());
            const bool earlier = who == apps.end() || apps.at(id).claim < who->second.claim;
            ask("seat_asked(" + apps.at(id).name + ")", {carIs(), earlier ? "earlier" : "later"});
        }
    }
    // Of these, which now lie in the middle by no act of the person: the one that they turned to last of all there. Or none.
    std::string top(const std::vector<std::string>& come) const {
        const auto when = [&](const std::string& id) {
            const auto t = turned.find(id);
            return t == turned.end() ? 0 : t->second;
        };
        long last = home;
        for (const auto& id : open) last = std::max(last, when(id));
        std::string who;
        for (const auto& id : come) if (when(id) > last) last = when(id), who = id;
        return who;
    }
};

Pane::Pane(const std::string& rules, Sink sink, Clock clock, double seconds)
    : s_(new State{Rules(rules), std::move(sink), std::move(clock), seconds}) {
    s_->rules.put({"+front(home)", "+pane_none"});
}
Pane::~Pane() = default;

PaneAnswer Pane::shown() const {
    const auto a = s_->ask("pane_asked", s_->now());
    PaneAnswer now;
    if (const auto [name, size] = within(a.said, "shows"); !name.empty()) {
        now.feature = s_->identity(name);
        now.size = size == "over" ? 2 : size == "beside" ? 1 : 0;
        now.why = within(a.said, "why").first;
        now.now = now.why == "barred" || now.why == "in_call";
    }
    return now;
}

// Asks what is shown and says it, if it is another answer. Only the way back to what is wanted waits, until the person
// has had their size for a while: a card that has their attention is their doing too, and the other causes do not wait.
void Pane::look(bool person, const std::string& middle) {
    auto now = shown();
    now.middle = middle;
    const bool same = now.feature == said_.feature;
    if (middle.empty() && same && now.size == said_.size && now.why == said_.why) return;
    if (same && !person && now.size > said_.size && now.why == "wanted" && s_->stepped && s_->clock() < *s_->stepped + s_->seconds) {  // tick asks again
        if (middle.empty()) return;
        now.size = said_.size, now.why = said_.why;
    }
    said_ = now;
    s_->sink(now);  // the last: it may ask here again
}

void Pane::apps(const std::vector<PaneApp>& apps) {
    std::map<std::string, State::Known> next;
    for (const auto& app : apps) {
        const auto was = s_->apps.find(app.id);
        const bool known = was != s_->apps.end();
        next[app.id] = {app, known ? was->second.name : "p" + std::to_string(++s_->names), known ? was->second.claim : 0};
        if (!known) s_->rules.arrives(next[app.id].name);
    }
    const auto occupant = s_->occupant();
    for (const auto& [id, k] : s_->apps) {
        const auto now = next.find(id);
        if (now == next.end() || !now->second.app.able) s_->ask((id == occupant ? "gone(" : "given_up(") + k.name + ")");
        if (now == next.end()) s_->rules.leaves(k.name);
    }
    s_->apps = std::move(next);
    s_->settle();
    look(false);
}

// What the car changes it changes back: who had the pane before has it again, and what lay in the middle lies there.
void Pane::car(Car state) {
    const bool parks = s_->car != Car::Parked && state == Car::Parked;
    const auto had = s_->occupant();
    s_->car = state;
    s_->settle();
    std::vector<std::string> come;
    for (const auto& id : s_->waiting())
        if (!s_->opened(id) && (id == had || (parks && s_->apps.at(id).app.parkedOnly)) && !s_->barred(s_->apps.at(id))) come.push_back(id);
    const auto middle = s_->top(come);
    if (!middle.empty()) s_->back = middle;
    look(false, middle);
}

void Pane::call(bool hasScreen) {
    s_->call = hasScreen;
    look(false);
}

void Pane::turned(bool again) {
    if (again && !s_->up.empty()) s_->turned[s_->up] = ++s_->turn, s_->beside = {};
    s_->attention = s_->clock();
    if ((s_->at_home = s_->up.empty())) s_->home = ++s_->turn;
    look(false);
}

// A card that came up in the middle has their attention; one that is closed has lost it. Put away to its glyph, it is
// Home they are at: that ends with the clock. One that waits for the pane and is no longer open waits no more.
void Pane::middle(const std::string& up, const std::vector<std::string>& open) {
    const auto before = std::exchange(s_->up, up);
    const auto were = std::exchange(s_->open, open);
    bool fewer = false;
    for (const auto& id : s_->waiting())
        if (std::find(were.begin(), were.end(), id) != were.end() && !s_->opened(id)) s_->ask("given_up(" + s_->apps.at(id).name + ")"), fewer = true;
    for (auto i = s_->full.begin(); i != s_->full.end();) i = s_->opened(*i) || *i == s_->opening ? std::next(i) : s_->full.erase(i);
    if (up == before) return fewer ? look(false) : void();
    s_->beside = {};
    if (!up.empty()) {
        if (up == s_->opening) s_->opening.clear();
        if (std::exchange(s_->back, {}) != up) {
            s_->turned[up] = ++s_->turn;
            s_->attention = s_->clock();
        }
        s_->at_home = false;
        return look(false);
    }
    s_->home = ++s_->turn;
    s_->at_home = s_->opened(before);
    if (s_->at_home) s_->attention = s_->clock();
    else if (s_->opening.empty()) s_->attention.reset(), s_->ask("quiet");
    look(false);
}

void Pane::opened(const std::string& view) {
    s_->full.insert(view);
    s_->opening = view;
    s_->beside = {};
    s_->attention = s_->clock();
    look(false);
}

void Pane::tick() {
    if (s_->attention && s_->clock() >= *s_->attention + s_->seconds) {
        s_->attention.reset();
        s_->at_home = false;
        s_->opening.clear();
        s_->ask("quiet");
    }
    look(false);
}

Pane::Where Pane::ask(const std::string& feature) { return open("ask_pane(", feature); }
Pane::Where Pane::claim(const std::string& feature) { return open("claim_pane(", feature); }

Pane::Where Pane::open(const char* request, const std::string& feature) {
    const auto k = s_->apps.find(feature);
    if (k == s_->apps.end()) return Where::Denied;
    const auto of = [&](const char* list) {
        const auto state = s_->rules.state();
        return std::any_of(state.begin(), state.end(), [&](const auto& a) { return a.rfind(list + k->second.name + ",", 0) == 0; });
    };
    const bool anew = !of("waits(") && (!of("pane(") || has(s_->rules.state(), "stance(put_away)"));
    auto with = s_->about(k->second);
    for (auto& r : s_->now()) with.push_back(r);
    const auto a = s_->ask(request + k->second.name + ")", with);
    if (a.denied) return Where::Denied;
    if (anew) k->second.claim = ++s_->turn;
    s_->attention = s_->clock();
    if (!within(a.said, "in_middle").first.empty()) {
        if (s_->up != feature) s_->opening = feature;
        look(false);
        return Where::Middle;
    }
    const auto before = s_->identity(within(a.said, "to_middle").first);
    if (anew) {
        s_->turned[feature] = s_->turn;
        // One whose picture may not be shown now finds the pane taken when it may.
        for (const auto& id : s_->waiting())
            if (auto& w = s_->apps.at(id); s_->barred(w) && (w.app.priority ? w.app.priority : 3) >= (k->second.app.priority ? k->second.app.priority : 3)) w.claim = ++s_->turn;
    }
    s_->beside = {feature, s_->opening.empty() ? s_->up : s_->opening};
    s_->opening.clear();
    s_->at_home = false;
    s_->stepped = s_->clock();
    look(true, before);
    return Where::Pane;
}

bool Pane::step(int by) { return take(by > 0 ? "step(larger)" : "step(smaller)"); }
bool Pane::hide() { return take("step(hide)"); }

bool Pane::take(const char* step) {
    // It has not come back yet from what held it, though it may (look): the step is one from what is seen.
    if (const int can = shown().size; can > said_.size && shown().feature == said_.feature) {
        if (!said_.size) return false;
        if (step == std::string("step(larger)")) {
            s_->attention.reset(), s_->at_home = false;
            s_->stepped = s_->clock();
            look(true);
            return true;
        }
    }
    const auto said = s_->ask(step, s_->now()).said;
    if (!has(said, "moved")) return false;
    s_->stepped = s_->clock();
    if (has(said, "to_pane")) s_->attention.reset(), s_->at_home = false;
    if (step == std::string("step(hide)")) s_->attention = s_->clock();
    s_->settle();  // put away, it leaves the pane to one that waits
    look(true);
    return true;
}

bool Pane::close() {
    const auto k = s_->apps.find(s_->occupant());
    if (k == s_->apps.end()) return false;
    s_->ask("close(" + k->second.name + ")");
    s_->attention = s_->clock();
    s_->settle();
    look(true);
    return true;
}

}  // namespace ivx::experience
