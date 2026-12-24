#pragma once

// What the Presenter shows and what L8 decided about it, joined for the screen (IVX-PLT-002 4: "L7 SHALL join view data and
// L8 decision regardless of arrival order"). Either may come first; only when both are there and say the same is there a
// face with options to press. Plain C++; it decides nothing: a pick goes to L8's Choices, which may still refuse it.

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "Choices.h"

namespace ivx::experience {

struct Subject {  // what a view is of and a decision is about: all of it must be the same
    uint64_t line = 0;     // the connection to the Presenter that it came by, or that its view came by
    std::string presentation, session, activity, profile;
    uint64_t policy = 0;   // the epoch of the policy
    uint64_t revision = 0;  // of the content
    bool operator==(const Subject& o) const {
        return line == o.line && presentation == o.presentation && session == o.session && activity == o.activity && profile == o.profile &&
               policy == o.policy && revision == o.revision;
    }
};

struct View {
    struct Option { std::string id, text; };
    Subject of;
    std::string text;
    std::vector<Option> options;
};

struct Decided {
    Subject of;
    uint64_t number = 0;  // L8's, rising: an older one changes nothing
    std::string choice;
    uint64_t epoch = 0, until = 0;
    std::vector<std::string> options;
};

class Offer {
public:
    struct Face {
        View view;
        uint64_t painted = 0;  // a press names the face it was made on
    };
    explicit Offer(Choices::Clock clock) : clock_(std::move(clock)) {}

    uint64_t connected();  // the new connection's number; nothing of the one before it is kept
    void lost();
    bool view(View view);
    bool decided(Decided decided);
    void revoked(const std::string& choice);
    void profile(const std::string& id);
    void policy(uint64_t epoch);

    const Face* face();
    // Once for a decision. What was pressed on a face that is no longer there is nothing.
    std::optional<Pick> press(uint64_t painted, const std::string& option, By by);

private:
    bool current(const Subject& of) const { return line_ && of.line == line_ && of.profile == profile_ && of.policy == policy_; }
    void drop();

    Choices::Clock clock_;
    uint64_t line_ = 0, lines_ = 0, number_ = 0, painted_ = 0, policy_ = 0;
    std::string profile_;
    std::optional<View> view_;
    std::optional<Decided> decided_;
    std::optional<Face> face_;
};

}  // namespace ivx::experience
