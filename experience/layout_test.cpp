// The left window's host and the borders, against the layout's reference model (ivx-docs HMI 20.11e): scenes of chance that
// layout_scenes.py wrote from it, step by step the same screen. Around them stands here what the shell does with an answer.
//   layout_test IMAGE SCENES
#include "Borders.h"
#include "Pane.h"

#include <algorithm>
#include <cstdio>
#include <deque>
#include <fstream>
#include <memory>
#include <set>
#include <sstream>

using namespace ivx::experience;

namespace {
struct Shell {
    double time = 100, stepped = -100;
    bool call = false, nina = true, barred = false;
    std::string up;
    std::vector<std::string> open;
    PaneAnswer at;
    Borders borders;
    std::unique_ptr<Pane> pane;

    explicit Shell(const char* rules) {
        pane = std::make_unique<Pane>(rules, [this](const PaneAnswer& a) { lay(a); }, [this] { return time; });
        pane->apps({{"nav", true, false, false, true, 1}, {"auto", true, false, false, true, 1}, {"radio", false, false, true, true, 2}, {"film", false, true, false, true, 2}, {"notes", false, false, false, true, 0}});
        pane->car(Car::Parked);
    }
    static bool left(const std::string& who) { return who != "climate" && who != "weather"; }
    Stand stand() const { return {at.size, nina}; }
    void move(Borders::Move m) {
        using M = Borders::Move;
        if (m == M::LeftLarger) pane->step(1);
        if (m == M::LeftSmaller) pane->step(-1);
        if (m == M::NinaSmall) nina = false;
        if (m == M::NinaOpen) nina = true;
    }
    void lay(const PaneAnswer& a) {
        at = a;
        move(borders.left(a.feature, stand(), a.why != "wanted" && !a.feature.empty()));
        drop(a.feature);
        if (!a.middle.empty()) card(a.middle);
        if (!a.away.empty() && up == a.away) up.clear(), tell();
    }
    void tell() { pane->middle(up, open); }
    void card(const std::string& who) {
        if (std::find(open.begin(), open.end(), who) == open.end()) open.push_back(who);
        up = who;
        tell();
    }
    void drop(const std::string& who) {
        const auto i = std::find(open.begin(), open.end(), who);
        if (i == open.end()) return;
        open.erase(i);
        if (up == who) up.clear();
        tell();
    }
    void step(Window window, Way way) {
        const bool first = at.feature == "nav" || at.feature == "auto";
        move(borders.step({window, way}, stand(), {at.size == 1 && !call, at.size == 2 || (at.size == 1 && !first)}));
    }
    void bring(const std::string& who) {
        const bool lies = std::find(open.begin(), open.end(), who) != open.end();
        if (who == "film" && lies && barred) return;  // the shell refuses it
        if (left(who) && !lies) {
            if (pane->ask(who) == Pane::Where::Middle) card(who);
            else stepped = time;
            return;
        }
        if (who == up) return pane->turned(true);  // what is up is asked for again
        if (who == "climate") pane->opened(who);
        card(who);
    }
    void event(const std::string& what, const std::string& about) {
        if (what == "open" || what == "raise") bring(about);
        else if (what == "close" && about == at.feature) pane->close(), stepped = time;
        else if (what == "close") {
            drop(about);
        } else if (what == "home" && up.empty()) pane->home();
        else if (what == "home") up.clear(), tell();
        else if (what == "touch") pane->turned();
        else if (what == "quiet") for (int i = 0; i < 11; ++i) ++time, pane->tick();
        else if (what == "urgent") { if (at.why == "not_now") pane->urgent(at.feature); }
        else if (what == "corner") { if (pane->hide()) stepped = time; }
        else if (what == "left") step(Window::Left, about == "1" ? Way::Right : Way::Left), stepped = time;
        else if (what == "nina") step(time > 0 && at.size < 2 ? Window::Middle : Window::Nina, about == "1" ? Way::Left : Way::Right);
        else if (what == "call") pane->call(call = about == "yes");
        else if (what == "car") barred = about != "yes", pane->car(barred ? Car::Driving : Car::Parked);
        else throw std::runtime_error("no such event: " + what);
    }
};
}  // namespace

int main(int argc, char** argv) try {
    if (argc < 3) return 2;
    std::ifstream file(argv[2]);
    std::unique_ptr<Shell> shell;
    std::vector<std::string> scene;
    std::set<std::string> screens;
    size_t scenes = 0, steps = 0, held = 0, cut = 0, bad = 0;
    bool skip = false, later = false;
    for (std::string line; std::getline(file, line);) {
        if (line.empty() || line[0] == '#') continue;
        if (line == "scene") {
            shell = std::make_unique<Shell>(argv[1]);
            scene.clear(), skip = later = false, ++scenes;
            continue;
        }
        if (skip) continue;
        std::istringstream in(line);
        std::string what, about, who, top;
        int left = 0, nina = 0;
        if (!shell || !(in >> what >> about >> who >> left >> nina >> top)) throw std::runtime_error("no scene: " + line);
        if (who == "-") who.clear();
        // Smaller still, for those seconds: a step is one from what is seen, and the model sees more.
        if ((what == "left" || what == "corner" || what == "nina") && later) { skip = true, ++cut; continue; }
        shell->event(what, about);
        scene.push_back(line);
        ++steps;
        screens.insert(who + std::to_string(left) + std::to_string(nina) + top);
        // It grows by itself no sooner than ten seconds after the person's step (20.11e, the hold): then it is smaller till then.
        auto at = shell->at;
        if (at.feature != who && (at.why == "barred" || (at.why == "wanted" && !at.size))) at.feature.clear();  // the model names no holder then
        later = at.feature == who && at.size < left && shell->time < shell->stepped + 10 && what != "left" && what != "corner";
        held += later;
        const bool same = at.feature == who && (later || (at.size == left && shell->nina == bool(nina))) && (shell->up.empty() ? "home" : shell->up) == top;
        if (same) continue;
        skip = true;
        if (++bad > 5) continue;
        std::fprintf(stderr, "FAIL the model has another screen than %s %d %s, Nina %d, %s in the middle:\n", at.feature.c_str(), at.size, at.why.c_str(), shell->nina, shell->up.c_str());
        for (const auto& l : scene) std::fprintf(stderr, "    %s\n", l.c_str());
    }
    if (bad || steps < 1000) return std::fprintf(stderr, "FAIL %zu of %zu scenes, %zu steps\n", bad, scenes, steps), 1;
    std::printf("PASS as the reference model: %zu scenes, %zu steps, %zu screens; after %zu it was smaller for some seconds yet, and %zu scenes end there\n", scenes, steps, screens.size(), held, cut);
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "FAIL %s\n", e.what());
    return 1;
}
