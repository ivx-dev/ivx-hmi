#pragma once

// Which activity is in front when several want to be: the reducer of IVX-EXP 5.1, before and after the ranking of
// attention/policy.hpp. It takes each source's claims in their order, freezes what holds now at a tick, ranks that, and
// after an interruption goes back only to what is still there (4.2). It says what should be in front; that L7 shows it is
// Reference's to confirm. A dial is not moved by it: that is Lease. In no image: nothing links it.

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace ivx::experience {

// Which kinds of claim there are, how each ranks, and who may make it. A source does not say its own rank (6.2).
struct AttentionPolicy {
    std::map<std::string, std::string> kinds;             // "ringing" -> call | explicit | gesture | voice | foreground | notice | background
    std::map<std::string, std::set<std::string>> sources; // a registered source -> the kinds it may claim
};

struct AttentionClaim {
    std::string id;       // the source's own
    std::string activity;
    std::string kind;
    std::string profile;  // empty: anybody's
    uint64_t until = 0;
    bool operator==(const AttentionClaim& o) const {
        return id == o.id && activity == o.activity && kind == o.kind && profile == o.profile && until == o.until;
    }
};

class Attention {
public:
    static constexpr size_t Sources = 8, Each = 8;  // together what the ranking takes: a flood of one takes no other's place
    using Clock = std::function<uint64_t()>;        // monotonic, ms
    explicit Attention(Clock clock) : clock_(std::move(clock)) {}

    // Empty, or why it is refused; then the one before stays whole.
    std::string policy(const AttentionPolicy& policy);

    // A source is there, new or again: the number of its session. What it claimed before is gone.
    std::optional<uint64_t> begin(const std::string& source);
    void gone(const std::string& source);

    struct Event {
        std::string source;
        uint64_t session = 0, sequence = 0;  // from 1 in a session, without a hole
        bool ended = false;                  // the claim of this id is over, and nothing else is said
        AttentionClaim claim;
    };
    // Gap, Full: the source counts for nothing until it has sent all it claims anew (wants, snapshot).
    enum class Took { Taken, Refused, Repeated, Old, Gap, Full };
    Took event(const Event& event);
    std::vector<std::string> wants() const;
    bool snapshot(const std::string& source, uint64_t session, uint64_t sequence, const std::vector<AttentionClaim>& all);

    void activity(const std::string& id, bool there);  // not said is not there
    void profile(const std::string& id);               // whose the settings are

    // All that a choice is made of; the same one gives the same choice.
    struct Cut {
        uint64_t now = 0, policy = 0;
        std::string incumbent;
        struct Source { std::string id; uint64_t session = 0, sequence = 0; };
        std::vector<Source> sources;
        struct One { std::string source; AttentionClaim claim; uint64_t rank = 0; };
        std::vector<One> claims;        // each may be chosen
        std::vector<std::string> back;  // where to go when there is no claim: the latest first
    };
    struct Front {
        std::string activity;                     // empty: Home
        std::string source, claim;                // empty: nobody claims it, it is gone back to
        uint64_t rank = 0, revision = 0;          // revision: rises when the activity or the claim is another
    };
    static Front choose(const Cut& cut);

    const Front& tick();  // freezes a cut and chooses. What comes after it waits for the next
    bool holds() const;   // what was chosen may still be applied; asked just before it is
    const Cut& cut() const { return cut_; }
    const Front& front() const { return front_; }

private:
    struct Stream {
        uint64_t session = 0, sequence = 0;
        bool whole = false;
        std::map<std::string, AttentionClaim> claims;
    };
    std::optional<uint64_t> rank(const std::string& source, const AttentionClaim& claim) const;
    bool may(const std::string& source, const AttentionClaim& claim, uint64_t now) const;
    void over(const AttentionClaim& claim);

    Clock clock_;
    AttentionPolicy policy_;
    uint64_t policies_ = 0, sessions_ = 0;
    std::map<std::string, Stream> streams_;
    std::set<std::string> there_;
    std::string profile_;
    std::vector<std::string> back_;  // native activities that were in front, the latest first; at most Each
    Cut cut_;
    Front front_;
};

}  // namespace ivx::experience
