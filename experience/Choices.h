#pragma once

// A choice that somebody offers the person, and the one answer to it (IVX-EXP 5.1, 7; EXP-T15, EXP-T16). It is chosen by
// voice, by touch or with a dial: each says the same choice and the same option, and the first that is admitted is the
// only one. Plain C++; it shows nothing and runs nothing: its owner is told once what was chosen.

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace ivx::experience {

struct Choice {
    std::string id;       // unique for its owner's session; one that was closed does not come back
    std::string owner;    // the service that offers it and carries it out
    uint64_t epoch = 0;   // of the experience session it was made for
    std::string profile;  // whose it is; empty: anybody's in the car
    uint64_t until = 0;   // on the clock that Choices was given, ms
    std::vector<std::string> options;  // their ids, as shown
};

enum class By { Voice, Touch, Dial };

struct Pick {
    std::string choice, option;
    uint64_t epoch = 0;
    By by = By::Touch;
};

struct Admission {
    bool admitted = false;
    std::string choice, option, reason;  // why not
};

class Choices {
public:
    using Clock = std::function<uint64_t()>;              // monotonic, ms
    using Chosen = std::function<void(const Choice&, const Pick&)>;  // once for each choice at most
    Choices(uint64_t epoch, Clock clock, Chosen chosen);

    // At most one is open. The owner's newer one takes the place of its own; another owner's waits outside: refused.
    Admission offer(const Choice& choice);
    Admission choose(const Pick& pick);

    // The dial goes along the options and stops at the ends; a press picks the marked one. Touch and voice do not need it.
    void mark(int step);
    Admission press();

    void profile(const std::string& id);     // who is in the car now; what was another's is closed
    void withdraw(const std::string& owner);  // it took its choice back, or its process is away
    void tick();

    const std::optional<Choice>& open() const { return open_; }
    const std::string& marked() const { return marked_; }

private:
    bool over() const { return !open_ || clock_() >= open_->until; }
    void close();

    const uint64_t epoch_;
    Clock clock_;
    Chosen chosen_;
    std::string profile_, marked_;
    std::optional<Choice> open_;
    std::vector<std::string> closed_;  // "owner/id", the newest last, a bounded number
};

}  // namespace ivx::experience
