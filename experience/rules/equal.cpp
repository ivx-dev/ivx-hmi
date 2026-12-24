// equal IMAGE [WALKS [EVENTS]]
// The reference (../Reference.cpp) and the rules under a small host are given the same events in random walks. After
// every event the record of the open cards (which, in which order, up or a glyph, whose, and what has the screen) and
// the answer (taken, the same already, refused) are compared. Exit 1 at the first record that differs, or when an
// answer did; the events to it are printed.
//
// The host here keeps what README.md leaves to a host: the order of the open cards, the times, what has gone on in a
// card, the card that was up before the settings. It reads nothing of the reference but the session's epoch. The
// layout answers every decision at once, applied or failed (one in twelve): a decision that waits for L7 while the
// next request comes is replay.cpp's to show, on the reference's own cases.
#include "Rules.h"
#include "experience/Reference.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

using namespace ivx::experience;
using S = std::string;
using V = std::vector<S>;

static const V Plugins{"radio", "weather", "hvac", "news", "phone", "maps"};

// The host of the rules: one request at a time with its readings, and the memory the rules do not keep.
struct Host {
    Rules r;
    const uint64_t& now;
    V order;                       // the open cards, the newest first
    std::map<S, uint64_t> left;    // when a card was last put or left the screen
    std::map<S, bool> went;        // something of it went on while its card was open
    std::map<S, int> goes;         // what its plugin says now: 1 goes on, 0 has ended; absent: says nothing
    std::map<S, bool> able;
    uint64_t used = 0;             // when the card that is up was last used
    S before;                      // the card that was up before the settings
    bool call = false;
    S car = "not_known";           // parked, ready, driving, not_known: as State Management says
    V atoms;
    S fired, answer;               // of the last request: the rules that fired; taken, same, refused
    std::map<S, long>* count = nullptr;
    long draws = 0;                // more than one rule could take a request

    Host(const uint64_t& clock, const char* image) : r(image), now(clock) {
        for (auto& f : Plugins) r.arrives(f), able[f] = true;
        r.put({"+front(home)"});
        atoms = r.state();
    }
    bool has(const S& a) const { return std::count(atoms.begin(), atoms.end(), a) > 0; }
    S up() const { for (auto& f : Plugins) if (has("up(" + f + ")")) return f; return {}; }
    S front() const { return has("front(settings)") ? "settings" : has("front(card)") ? "card" : has("front(home)") ? "home" : "NONE"; }
    bool open(const S& f) const { return has("up(" + f + ")") || has("docked(" + f + ")"); }
    bool nina(const S& f) const { return has("by(" + f + ",nina)"); }

    void ask(V readings, const S& request) {
        readings.push_back(call ? "call" : "no_call");
        const auto a = r.ask(request, readings);
        draws += a.could > 1;
        fired.clear();
        for (auto& f : a.fired) {
            fired += (fired.empty() ? "" : " ") + f;
            if (count) ++(*count)[f.substr(0, f.find('['))];
        }
        if (fired.empty()) { fired = "(no rule)"; if (count) ++(*count)["(no rule: " + request.substr(0, request.find('(')) + ")"]; }
        atoms = r.state();
        answer = a.denied ? "refused" : a.kept ? "same" : "taken";
    }
    void forget() {  // what is shut is not remembered
        order.erase(std::remove_if(order.begin(), order.end(), [&](const S& f) { return !open(f); }), order.end());
        for (auto& f : Plugins) if (!open(f)) { went[f] = false; left.erase(f); }
    }
    void glyphGoes(const S& f) { ask({}, "faded(" + f + ")"); forget(); }
    // A request of a person, of Nina or of the time. `card`: the plugin whose card it puts, if it puts one. `fails`:
    // the layout does not do what was decided, and it is taken back as it was.
    void decide(const V& readings, const S& request, const S& card = {}, bool claimed = false, bool fails = false) {
        const S snapshot = r.snapshot(), wasUp = up(), wasFront = front();
        ask(readings, request);
        const S said = answer, did = fired;
        if (said == "refused") return;
        const bool shown = front() != wasFront || up() != wasUp;  // the layout has something to do
        if (shown && fails) { r.restore(snapshot); atoms = r.state(); used = now; return; }
        if (shown || said == "same") used = now;
        if (shown && !wasUp.empty() && open(wasUp)) left[wasUp] = now;
        if (!card.empty() && open(card) && (shown || claimed)) {  // its card was put
            const auto at = std::find(order.begin(), order.end(), card);
            if (at == order.end() || claimed) {  // a new one, and her answer, is the newest
                if (at != order.end()) order.erase(at);
                order.insert(order.begin(), card);
            }
            left[card] = now;
            went[card] = went[card] || (goes.count(card) && goes[card] == 1);
            while (order.size() > Glyphs) {  // the row is full: the one that left the screen longest ago goes
                S oldest;
                for (auto& g : order) if (g != up() && g != card && (oldest.empty() || left[g] <= left[oldest])) oldest = g;
                const auto before = order.size();
                glyphGoes(oldest);
                if (order.size() == before) break;  // no rule let it go: the record says so, the walk does not hang
            }
        }
        if (!wasUp.empty() && wasUp != up() && open(wasUp)) {  // it left the screen
            left[wasUp] = now;
            if (went[wasUp] && goes.count(wasUp) && goes[wasUp] == 0) glyphGoes(wasUp);  // what went on has ended: no glyph
        }
        if (request == "settings_asked" && shown) before = wasUp;
        forget();
        answer = said; fired = did;
    }
    // ---- the events, as IVI Core gives them
    void select(const S& f, bool glyph, bool fails) {
        decide({(able[f] ? "able(" : "unable(") + f + ")"}, (glyph ? "switch(" : "ask(") + f + ")", f, false, fails);
    }
    void claim(const S& f, bool fails) {  // no decision waits here: the settings count when they are up
        decide({(able[f] ? "able(" : "unable(") + f + ")", front() == "settings" ? "at_settings" : "not_at_settings"}, "claim(" + f + ")", f, true, fails);
    }
    void home(bool fails) { decide({}, "home_asked", {}, false, fails); }
    void dock(bool fails) { decide({}, "dock_asked", {}, false, fails); }
    void close(const S& f, bool fails) { decide({}, "close(" + f + ")", {}, false, fails); }
    void close(bool fails) {
        const bool back = front() == "settings" && !before.empty() && open(before);  // its card is put again
        decide({before.empty() ? S("was_none") : "was(" + before + ")"}, "close_asked", back ? before : S(), false, fails);
    }
    void settings(bool fails) { decide({}, "settings_asked", {}, false, fails); }
    void dial(bool forward, bool fails) {  // Home stands before the first open card and after the last
        if (order.empty()) { fired = "-"; answer = "refused"; return; }
        const size_t n = order.size() + 1, at = up().empty() ? 0 : size_t(std::find(order.begin(), order.end(), up()) - order.begin()) + 1;
        const size_t to = (at % n + (forward ? 1 : n - 1)) % n;
        if (!to) home(fails);
        else { const S f = order[to - 1]; decide({"able(" + f + ")"}, "switch(" + f + ")", f, false, fails); }
    }
    void removed(const S& f) {  // a fact: it is never taken back
        able[f] = false;
        if (!open(f)) { fired = "-"; return; }
        ask({"unable(" + f + ")"}, "gone(" + f + ")");
        forget();
    }
    void useOf(const S& f) { if (f == up()) used = now; }
    void active(const S& f, std::optional<bool> on) {
        const std::optional<bool> is = goes.count(f) ? std::optional<bool>(goes[f] == 1) : std::nullopt;
        fired = "-";
        if (is == on) return;
        if (on) goes[f] = *on; else goes.erase(f);
        if (!open(f)) return;
        went[f] = went[f] || on.value_or(false);
        if (f != up() && went[f] && on == false) glyphGoes(f);
    }
    void time(bool fails) {
        fired = "-";
        for (const auto& f : V(order))
            if (f != up() && !went[f] && now - left[f] >= AnswersGlyphMs) glyphGoes(f);
        const S f = up();
        if (!f.empty() && now - used >= (nina(f) ? NinasCardMs : PersonsCardMs)) decide({}, "rested(" + f + ")", {}, false, fails);
    }
    // What follows from the state, asked after every change: what the dials are for, and whether text is typed.
    S follows() {
        S s;
        for (const auto& [request, readings] : {std::pair<S, V>{"dials_asked", {call ? "call" : "no_call"}}, {"typing_asked", {"car_is(" + car + ")"}}}) {
            const auto a = r.ask(request, readings);
            draws += a.could > 1;
            for (auto& f : a.fired) if (count) ++(*count)[f.substr(0, f.find('['))];
            s += a.said.size() == 1 ? " " + a.said.front() : " NOT ONE ANSWER to " + request;
        }
        return s;
    }
    S record() const {
        S s;
        for (auto& f : order) s += f + (has("up(" + f + ")") ? ":up" : has("docked(" + f + ")") ? ":docked" : ":NOT OPEN") + (nina(f) ? ":nina " : has("by(" + f + ",person)") ? ":person " : ":NOBODY ");
        for (auto& f : Plugins) if (open(f) && !std::count(order.begin(), order.end(), f)) s += f + ":OPEN AND NOT IN THE ORDER ";
        for (size_t i = 1; i < atoms.size(); ++i) if (atoms[i] == atoms[i - 1]) s += "TWICE " + atoms[i] + " ";
        return s + "front=" + front();
    }
};

static S record(const Projection& p) {
    S s; bool up = false;
    for (auto& c : p.stack) { s += c.feature + (c.up ? ":up" : ":docked") + (c.nina ? ":nina " : ":person "); up |= c.up; }
    s += S("front=") + (p.settings ? "settings" : up ? "card" : "home");
    switch (p.dials) {
    case Dials::None: s += " dials_none"; break;
    case Dials::Home: s += " dials(home)"; break;
    case Dials::Card: s += " dials(card)"; break;
    case Dials::Settings: s += " dials(settings)"; break;
    }
    return s + (p.text ? " typing" : " no_typing");
}

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("equal IMAGE [walks [steps]]\n"); return 2; }
    const int walks = argc > 2 ? std::atoi(argv[2]) : 200, steps = argc > 3 ? std::atoi(argv[3]) : 400;
    long compared = 0, differ = 0, answers = 0, failed = 0, draws = 0;
    std::map<S, long> seen, rules;
    std::map<S, std::pair<long, S>> answerDiffers;
    for (int w = 0; w < walks && !differ; ++w) {
        std::mt19937 rnd(1000 + w);
        auto pick = [&](int n) { return int(rnd() % n); };
        uint64_t now = 1'000'000;
        // the reference
        Reference ref([&] { return now; });
        std::deque<Decision> pending;
        int said = -1; S why;  // its answer to the last event: 0 pending, 1 denied, 2 done
        ref.connect([&](const Decision& d) { said = int(d.status); why = d.reason; if (d.status == DecisionStatus::Pending) pending.push_back(d); }, [](const Projection&) {});
        std::map<S, Eligibility> can;
        uint64_t revision = 0, request = 0, claimNo = 0;
        auto registry = [&] {
            RegistryInput in; in.revision = ++revision;
            for (auto& f : Plugins) { Feature x; x.id = f; x.generation = 1; x.eligibility = can[f]; x.presentations = {{f + ".full", "full"}}; in.features.push_back(x); }
            ref.registry(in);
        };
        auto settle = [&](bool fails) {
            while (!pending.empty()) {
                const auto d = pending.front(); pending.pop_front();
                Feedback fb; fb.decision = d.decision; fb.epoch = d.epoch; fb.generation = d.generation;
                fb.outcome = fails ? Outcome::Failed : Outcome::Applied; fb.presentation = d.target; fb.personaVisible = d.personaVisible; fb.layoutRevision = 1;
                ref.feedback(fb);
            }
        };
        for (auto& f : Plugins) can[f] = Eligibility::Eligible;
        registry(); settle(false);
        // the rules under their host
        Host host(now, argv[1]);
        host.count = &rules;
        std::deque<S> trail;
        for (int i = 0; i < steps && !differ; ++i) {
            const S f = Plugins[pick(int(Plugins.size()))];
            const bool fails = pick(12) == 0;
            now += uint64_t(pick(3)) * 1000;
            Intent in; in.request = ++request; in.epoch = ref.projection().epoch; in.origin = "launcher";
            S what; bool answered = true;  // answered: one request went to both, and the answers are compared
            said = -1; why.clear(); host.fired = "-"; host.answer.clear();
            switch (pick(19)) {
            case 0: case 1: case 2: {
                const bool glyph = pick(3) == 0;
                in.kind = IntentKind::Select; in.target = f + ".full"; in.origin = glyph ? "glyph" : "launcher";
                what = S(glyph ? "glyph " : "open ") + f; ref.submit(in); host.select(f, glyph, fails); break; }
            case 3: in.kind = IntentKind::Home; what = "home"; ref.submit(in); host.home(fails); break;
            case 4: in.kind = IntentKind::Dock; what = "dock"; ref.submit(in); host.dock(fails); break;
            case 5: in.kind = IntentKind::Close; in.target = f + ".full"; what = "close " + f; ref.submit(in); host.close(f, fails); break;
            case 6: in.kind = IntentKind::Close; what = "close"; ref.submit(in); host.close(fails); break;
            case 7: in.kind = IntentKind::Settings; what = "settings"; ref.submit(in); host.settings(fails); break;
            case 8: case 9: case 10: {
                Claim c; c.id = "c" + std::to_string(++claimNo); c.number = 1; c.epoch = in.epoch; c.feature = f; c.tool = "t";
                what = "claim " + f; ref.claim(c); host.claim(f, fails); break; }
            case 11: host.call = !host.call; what = host.call ? "call" : "call-over"; ref.call(host.call); answered = false; break;
            case 12: {
                const bool off = can[f] == Eligibility::Eligible;
                can[f] = off ? Eligibility::Disabled : Eligibility::Eligible; what = (off ? "off " : "on ") + f;
                registry(); if (off) host.removed(f); else host.able[f] = true; answered = false; break; }
            case 13: { const bool fwd = pick(2); in.kind = fwd ? IntentKind::Next : IntentKind::Previous; what = fwd ? "next" : "previous"; ref.submit(in); host.dial(fwd, fails); break; }
            case 14: case 15: {
                static const uint64_t spans[]{30'000, 95'000, 185'000, 400'000, 650'000};
                const auto span = spans[pick(5)]; now += span; what = "time +" + std::to_string(span / 1000) + "s";
                ref.tick(); host.time(fails); answered = false; break; }
            case 16: what = "use " + f; ref.use(f); host.useOf(f); answered = false; break;
            case 17: {
                static const std::pair<Car, const char*> cars[]{{Car::Parked, "parked"}, {Car::Ready, "ready"}, {Car::Driving, "driving"}, {Car::Unknown, "not_known"}};
                const auto& [state, name] = cars[pick(4)];
                what = S("car ") + name; ref.car(state); host.car = name; answered = false; break; }
            default: {
                const int v = pick(3); const std::optional<bool> on = v == 0 ? std::optional<bool>(true) : v == 1 ? std::optional<bool>(false) : std::nullopt;
                what = S(v == 0 ? "goes-on " : v == 1 ? "ended " : "says-nothing ") + f; ref.active(f, on); host.active(f, on); answered = false; break; }
            }
            const bool hadPending = !pending.empty();
            settle(fails);
            if (hadPending && fails) { ++failed; what += " (the layout failed)"; }
            const S a = record(ref.projection()), b = host.record() + host.follows();
            ++compared; ++seen[what.substr(0, what.find(' '))];
            if (answered && said >= 0) {
                ++answers;
                const S refSays = said != 1 ? "taken" : why == "already applied" ? "same" : "refused";
                const S hostSays = host.answer == "same" && what.rfind("claim", 0) == 0 ? S("taken") : host.answer;
                if (refSays != hostSays) {
                    auto& x = answerDiffers[what.substr(0, what.find(' ')) + ": the reference says " + refSays + (said == 1 ? " (" + why + ")" : "") + ", the rules " + hostSays + " [" + host.fired.substr(0, host.fired.find('[')) + "]"];
                    if (!x.first++) x.second = "walk " + std::to_string(w) + " step " + std::to_string(i) + ": " + what + " after " + (trail.empty() ? S("the start") : trail.back());
                }
            }
            trail.push_back(std::to_string(now / 1000) + "s " + what + "  [" + host.fired + "]  => " + a); if (trail.size() > size_t(std::getenv("TRAIL") ? std::atoi(std::getenv("TRAIL")) : 10)) trail.pop_front();
            draws += std::exchange(host.draws, 0);
            if (a != b) {
                ++differ;
                std::printf("DIFFER in walk %d at step %d, after: %s (rules fired: %s)\n  the reference: %s\n  the rules:     %s\n  the steps to it:\n", w, i, what.c_str(), host.fired.c_str(), a.c_str(), b.c_str());
                for (auto& t : trail) std::printf("    %s\n", t.c_str());
                std::printf("  the host's memory at %llu s:", (unsigned long long)(now / 1000));
                for (auto& g : Plugins) if (host.left.count(g) || host.went[g] || host.goes.count(g))
                    std::printf(" %s left %llu%s%s", g.c_str(), (unsigned long long)(host.left.count(g) ? host.left[g] / 1000 : 0), host.went[g] ? " went" : "", host.goes.count(g) ? (host.goes[g] ? " goes" : " ended") : "");
                std::printf("; used %llu, before '%s'\n", (unsigned long long)(host.used / 1000), host.before.c_str());
            }
        }
    }
    std::printf("%ld events compared in %d walks of %d, %ld of them with a layout that failed; %ld differ\n", compared, walks, steps, failed, differ);
    long ad = 0; for (auto& [k, v] : answerDiffers) ad += v.first;
    std::printf("%ld answers compared (taken, the same already, refused); %ld differ, in %zu kinds\n", answers, ad, answerDiffers.size());
    for (auto& [k, v] : answerDiffers) std::printf("  %6ld  %s\n          first: %s\n", v.first, k.c_str(), v.second.c_str());
    std::printf("events:"); for (auto& [k, n] : seen) std::printf(" %s %ld", k.c_str(), n);
    std::printf("\nrules fired:"); for (auto& [k, n] : rules) std::printf(" %s %ld", k.c_str(), n);
    std::printf("\n");
    std::printf("%ld times more than one rule could take a request\n", draws);
    if (!differ && !ad && !draws) std::puts("PASS the rules under their host and the reference: the same open cards and the same answer after every event");
    return differ || ad || draws ? 1 : 0;
}
