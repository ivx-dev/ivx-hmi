#pragma once

// The left pane's host (IVX-HMI 20.11a to 20.11e): it holds the pane's state in the rules of rules/experience.llp, asks them, and
// keeps what is an order or a clock's: what was opened first and turned to last, how long the person's attention stays in the
// middle, and how long the pane does not come back by itself after a step of theirs. One that was opened and has not the pane
// waits: it has it when the rules say so, by itself. Whose the pane is and how large, the rules say. Plain C++, no Qt; one thread.
// Not here: the finger that is down. The shell has it, and lays an answer out when there is none, or at once if `now`.

#include "Experience.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ivx::experience {

// An application that asks for the pane, from its descriptor.
struct PaneApp {
    std::string id;
    bool returns = false;     // folded: returns | stays
    bool parkedOnly = false;  // its picture may be shown only while the car is known to be parked
    bool givesWay = false;    // on_full: fold: folded away for an opened view that would like all that is free
    bool able = true;         // neither off nor failed
    int priority = 0;         // for the pane: 1 the first, 2 the second, 0 none
};

struct PaneAnswer {
    std::string feature;  // empty: nobody's
    int size = 0;         // 0 folded away, 1 beside the middle, 2 over it
    bool now = false;     // it waits for no finger: a picture that may not be shown, or a call
    std::string why;      // wanted | barred | in_call | attention | room | not_now; for the log
    std::string middle = {};  // said once: who comes up in the middle with this: it had the pane, or may be shown again
    std::string away = {};    // said once: who leaves the middle for its card on Home: its picture may not be shown now
};

class Pane {
public:
    using Sink = std::function<void(const PaneAnswer&)>;
    using Clock = std::function<double()>;  // seconds; it never goes back
    enum class Where { Pane, Middle, Denied };

    // `rules` is the path of experience.rules. An engine that does not take it, now or later, is an exception.
    Pane(const std::string& rules, Sink sink, Clock clock, double seconds = 10);
    ~Pane();

    // What there is and what goes on.
    void apps(const std::vector<PaneApp>& apps);  // all of them, at each change
    void car(Car state);
    void call(bool hasScreen);
    void middle(const std::string& up, const std::vector<std::string>& open);  // the card that is up there, and all open ones
    void tick();  // about each second

    // The person opens it, or taps its tab. Middle: the pane is taken; it opens there, and waits for the pane.
    Where ask(const std::string& feature);
    // The person opens a view in the middle whose tip is `full`: it has all that is free. A pane that gives way is folded
    // away while that view is up, or until the person asks for the pane. Any other is beside the middle at most, as for a card.
    void opened(const std::string& view);

    // Two fingers move what is up in the middle to the left. Middle: another keeps the pane; it stays, waits, and no longer asks for
    // all that is free, so that one which gave way is there again beside it.
    Where put(const std::string& feature);

    // What else the person asks. False: refused, or nothing moved.
    bool step(int by);                     // two fingers: 1 larger, -1 smaller
    bool hide();                           // the fold button, or a word to Nina
    bool close();                          // the cross
    void turned(bool again = false);       // they touched the middle, or (again) asked for what is up there
    void home();                           // Home's button, there already

    // The occupant has something that cannot wait (navigation: a turn). One that was folded away for now is there again, at once;
    // nothing else changes by it, and nothing at all if it is another's.
    void urgent(const std::string& feature);

    // Nina's tool of such an application succeeded: her word is the person's, and the priorities are the same (20.11d).
    // Middle: another keeps the pane, so hers is in the middle, and waits.
    Where claim(const std::string& feature);

    const PaneAnswer& answer() const { return said_; }  // the last one given

private:
    PaneAnswer shown() const;
    void look(bool person, const std::string& middle = {}, const std::string& away = {});
    Where open(const char* request, const std::string& feature);
    bool take(const char* step);
    struct State;
    std::unique_ptr<State> s_;
    PaneAnswer said_;
};

}  // namespace ivx::experience
