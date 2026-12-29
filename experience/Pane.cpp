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
        long asked = 0;    // when the person last asked for it, by its opening or its tab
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
    std::string back = {};                  // comes up by itself, and has nobody's attention by it
    std::string sent = {};                  // was up when its picture was forbidden: on Home as its card until the car stands
    std::set<std::string> full = {};        // the open views that would like all that is free
    long turn = 0, home = 0;                // an order, not a time
    std::map<std::string, long> turned = {};  // what was turned to in the middle, and when
    std::optional<double> attention = {};   // the last of what turned the person to the middle, Home or a card, until it is over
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
        return {carIs(), attention ? "middle_turned" : "middle_quiet", room() ? "room_asked" : "no_room_asked"};
    }
    bool room() const {
        const auto& view = opening.empty() ? up : opening;
        const auto who = apps.find(occupant());
        return who != apps.end() && full.count(view) && when(view) > who->second.asked;
    }
    long when(const std::string& view) const {
        const auto t = turned.find(view);
        return t == turned.end() ? 0 : t->second;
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

    // What is up in the middle and may not be shown now: it goes to its card, and is up again when it may.
    bool forbidden() const {
        const auto k = apps.find(up);
        return k != apps.end() && barred(k->second);
    }

    // Each that waits is asked for: the pane may be free, or its picture may be shown again.
    void settle() {
        for (const auto& id : waiting()) {
            const auto who = apps.find(occupant());
            const bool earlier = who == apps.end() || apps.at(id).claim < who->second.claim;
            ask("seat_asked(" + apps.at(id).name + ")", {carIs(), earlier ? "earlier" : "later"});
        }
    }
    // On top in the middle is what was turned to there last of all, if it may lie there now; else Home (20.11e). Of these, which came
    // to the middle by no act of the person: the one that is it, or none.
    std::string top(const std::vector<std::string>& come) const {
        long last = home;
        std::string who;
        for (const auto& [id, t] : turned)
            if (t > last && there(id)) last = t, who = id;
        return std::find(come.begin(), come.end(), who) == come.end() ? std::string() : who;
    }
    bool there(const std::string& id) const {
        const auto k = apps.find(id);
        return opened(id) || (k != apps.end() && !has(rules.state(), ("idle(" + k->second.name + ")").c_str()));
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
void Pane::look(bool person, const std::string& middle, const std::string& away) {
    auto now = shown();
    now.middle = middle;
    now.away = away;
    now.now = now.now || !away.empty();
    const bool same = now.feature == said_.feature;
    const bool once = !middle.empty() || !away.empty();
    if (!once && same && now.size == said_.size && now.why == said_.why) return;
    if (same && !person && now.size > said_.size && now.why == "wanted" && s_->stepped && s_->clock() < *s_->stepped + s_->seconds) {  // tick asks again
        if (!once) return;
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
        next[app.id] = {app, known ? was->second.name : "p" + std::to_string(++s_->names), known ? was->second.claim : 0, known ? was->second.asked : 0};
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

// What the car changes it changes back: who had the pane before has it again, and what lay in the middle lies there. A film that was
// up there is its card on Home meanwhile.
void Pane::car(Car state) {
    const bool changes = s_->car != state;
    s_->car = state;
    s_->settle();
    std::vector<std::string> come;
    for (const auto& id : s_->waiting())
        if ((!s_->opened(id) || id == s_->sent) && !s_->barred(s_->apps.at(id))) come.push_back(id);
    const auto middle = changes ? s_->top(come) : std::string();
    if (!middle.empty()) s_->back = middle;
    if (state == Car::Parked) s_->sent.clear();
    const bool leaves = changes && s_->forbidden();
    if (leaves) s_->sent = s_->up;
    look(false, middle, leaves ? s_->up : std::string());
}

void Pane::call(bool hasScreen) {
    s_->call = hasScreen;
    look(false);
}

void Pane::turned(bool again) {
    if (again && !s_->up.empty()) {
        s_->turned[s_->up] = ++s_->turn;
    } else if (said_.size == 2) {
        return;  // the middle is not there
    }
    s_->attention = s_->clock();
    look(false);
}

void Pane::home() {
    s_->home = ++s_->turn;
    s_->attention = s_->clock();
    look(false);
}

// A card that came up in the middle has their attention; one that is closed has lost it, and leaves Home. One that waits for
// the pane and is no longer open waits no more.
void Pane::middle(const std::string& up, const std::vector<std::string>& open) {
    const auto before = std::exchange(s_->up, up);
    const auto were = std::exchange(s_->open, open);
    bool fewer = false;
    const auto away = [&](const std::string& id) { return id == s_->sent && s_->barred(s_->apps.at(id)); };  // its sign on Home has its time
    for (const auto& id : s_->waiting())
        if (std::find(were.begin(), were.end(), id) != were.end() && !s_->opened(id) && !away(id)) s_->ask("given_up(" + s_->apps.at(id).name + ")"), fewer = true;
    for (auto i = s_->full.begin(); i != s_->full.end();) i = s_->opened(*i) || *i == s_->opening ? std::next(i) : s_->full.erase(i);
    for (auto i = s_->turned.begin(); i != s_->turned.end();) i = s_->there(i->first) || i->first == s_->opening ? std::next(i) : s_->turned.erase(i);
    if (up == before) return fewer ? look(false) : void();
    if (s_->forbidden()) return look(false, {}, up);  // brought up by the dial or a word: it is not asked for while the car moves
    if (!up.empty()) {
        const bool opening = up == s_->opening;
        if (opening) s_->opening.clear();
        if (std::exchange(s_->back, {}) != up) {
            if (!opening || !s_->full.count(up)) s_->turned[up] = ++s_->turn;  // of a full one that was said when it was asked for
            s_->attention = s_->clock();
        }
        return look(false);
    }
    const bool still = before == s_->occupant() || (!s_->sent.empty() && before == s_->sent && away(before));
    if (still) return look(false);  // it has the pane now, or may not be shown: the person turned to nothing
    s_->home = ++s_->turn;
    if (s_->opened(before)) s_->attention = s_->clock();
    else if (s_->opening.empty()) s_->attention.reset(), s_->ask("quiet");
    look(false);
}

void Pane::opened(const std::string& view) {
    s_->full.insert(view);
    s_->opening = view;
    s_->turned[view] = ++s_->turn;
    s_->attention = s_->clock();
    look(false);
}

void Pane::tick() {
    if (s_->attention && s_->clock() >= *s_->attention + s_->seconds) {
        s_->attention.reset();
        if (!s_->opened(s_->opening)) s_->turned.erase(s_->opening);  // it never came
        s_->opening.clear();
        s_->ask("quiet");
    }
    look(false);
}

Pane::Where Pane::ask(const std::string& feature) { return open("ask_pane(", feature); }
Pane::Where Pane::claim(const std::string& feature) { return open("claim_pane(", feature); }

Pane::Where Pane::put(const std::string& feature) {
    const auto where = ask(feature);
    if (where == Where::Middle && s_->full.erase(feature)) s_->stepped = s_->clock(), look(true);
    return where;
}

Pane::Where Pane::open(const char* request, const std::string& feature) {
    const auto k = s_->apps.find(feature);
    if (k == s_->apps.end()) return Where::Denied;
    const auto of = [&](const char* list) {
        const auto state = s_->rules.state();
        return std::any_of(state.begin(), state.end(), [&](const auto& a) { return a.rfind(list + k->second.name + ",", 0) == 0; });
    };
    const bool shown_before = s_->occupant() == feature && shown().size > 0;
    const bool anew = !of("waits(") && (!of("pane(") || has(s_->rules.state(), "stance(put_away)"));
    auto with = s_->about(k->second);
    for (auto& r : s_->now()) with.push_back(r);
    const auto a = s_->ask(request + k->second.name + ")", with);
    if (a.denied) return Where::Denied;
    if (has(a.said, ("kept(" + k->second.name + ")").c_str()) || (!anew && within(a.said, "in_middle").first.empty() && shown_before)) return s_->stepped = s_->clock(), look(true), Where::Pane;  // it is on the screen
    k->second.asked = ++s_->turn;
    if (anew) k->second.claim = s_->turn;
    if (!within(a.said, "in_middle").first.empty()) {
        s_->attention = s_->clock();
        if (s_->up != feature) s_->opening = feature;
        else s_->turned[feature] = ++s_->turn;
        look(false);
        return Where::Middle;
    }
    const auto before = s_->identity(within(a.said, "to_middle").first);
    if (!before.empty()) s_->turned[before] = ++s_->turn, s_->back = before;
    // One whose picture may not be shown now finds the pane taken when it may.
    if (anew)
        for (const auto& id : s_->waiting())
            if (auto& w = s_->apps.at(id); s_->barred(w) && w.app.priority == k->second.app.priority) w.claim = ++s_->turn;
    s_->opening.clear();
    s_->stepped = s_->clock();
    look(true, before);
    return Where::Pane;
}

void Pane::urgent(const std::string& feature) {
    if (feature.empty() || feature != s_->occupant() || !has(s_->rules.state(), "stance(set_aside)")) return;
    s_->ask("quiet");
    look(true);
}

bool Pane::step(int by) { return take(by > 0 ? "step(larger)" : "step(smaller)"); }
bool Pane::hide() { return take("step(hide)"); }

bool Pane::take(const char* step) {
    // It has not come back yet from what held it, though it may (look): the step is one from what is seen.
    if (const int can = shown().size; can > said_.size && shown().feature == said_.feature) {
        if (!said_.size) return false;
        if (step == std::string("step(larger)")) {
            s_->attention.reset();
            s_->stepped = s_->clock();
            look(true);
            return true;
        }
    }
    const auto said = s_->ask(step, s_->now()).said;
    if (!has(said, "moved")) return false;
    s_->stepped = s_->clock();
    if (has(said, "to_pane")) s_->attention.reset();
    if (step == std::string("step(hide)")) s_->attention = s_->clock();
    s_->settle();  // put away, it leaves the pane to one that waits
    look(true);
    return true;
}

bool Pane::close() {
    const auto k = s_->apps.find(s_->occupant());
    if (k == s_->apps.end()) return false;
    // It was turned to in the middle before it had the pane, and Home was there since: Home stays, and no older card comes up.
    if (s_->up.empty() && !s_->top({k->first}).empty()) s_->home = ++s_->turn;
    s_->ask("close(" + k->second.name + ")");
    s_->turned.erase(k->first);
    s_->settle();
    look(true);
    return true;
}

}  // namespace ivx::experience
