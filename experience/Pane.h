#pragma once

// The left pane's host (IVX-HMI 20.11a): it holds the pane's state in the rules of rules/experience.llp, asks them, and
// keeps what is a clock's: how long the person's attention stays in the middle, and how long the pane does not come
// back by itself after a step of theirs. Whose the pane is and how large, the rules say. Plain C++, no Qt; one thread.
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
    bool able = true;         // neither off nor failed
};

struct PaneAnswer {
    std::string feature;  // empty: nobody's
    int size = 0;         // 0 folded away, 1 beside the middle, 2 over it
    bool now = false;     // it waits for no finger: a picture that may not be shown, or a call
    std::string why;      // wanted | barred | in_call | attention; for the log
};

class Pane {
public:
    using Sink = std::function<void(const PaneAnswer&)>;
    using Clock = std::function<double()>;  // seconds; it never goes back
    enum class Claimed { Pane, Middle, Denied };

    // `rules` is the path of experience.rules. An engine that does not take it, now or later, is an exception.
    Pane(const std::string& rules, Sink sink, Clock clock, double seconds = 10);
    ~Pane();

    // What there is and what goes on.
    void apps(const std::vector<PaneApp>& apps);  // all of them, at each change
    void car(Car state);
    void call(bool hasScreen);
    void middle(const std::string& up, const std::vector<std::string>& open);  // the card that is up there, and all open ones
    void tick();  // about each second

    // What the person asks. False: refused, or nothing moved.
    bool ask(const std::string& feature);  // they open it, or tap its tab
    bool step(int by);                     // two fingers: 1 larger, -1 smaller
    bool hide();                           // the fold button, or a word to Nina
    bool close();                          // the cross
    void turned();                         // they touched the middle, or spoke of it

    // Nina's tool of such an application succeeded. Middle: another has the pane, so hers is a card as any other.
    Claimed claim(const std::string& feature);

    const PaneAnswer& answer() const { return said_; }  // the last one given

private:
    void look(bool person);
    bool take(const char* step);
    struct State;
    std::unique_ptr<State> s_;
    PaneAnswer said_;
};

}  // namespace ivx::experience
