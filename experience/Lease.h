#pragma once

// Whose a dial is: the native thing's in front, or for a while Nina's (IVX-EXP 7.4, Temporary Nina binding lease). Policy
// alone, plain C++. It says whose the dial should be; that a turn counts only once the dial's face shows it is the barrier
// after this one (EXP-T02, T05: ivx sitl/native). In no image: nothing links it.

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>

namespace ivx::experience {

struct Bound {
    std::string activity, capability, target;
    bool operator==(const Bound& o) const { return activity == o.activity && capability == o.capability && target == o.target; }
};

struct DialOffer {
    std::string id;       // one that is over does not come back
    std::string session;  // Nina's
    uint64_t epoch = 0;   // of the experience session
    std::string profile;
    Bound bound;
    bool asked = false;   // the person began the task that it is for; else it is of something in the background
    uint64_t until = 0;
};

enum class Lent { Granted, Deferred, Denied };  // Deferred: the hand is turning, or a call is up; it may be offered again

class Lease {
public:
    struct Answer { Lent lent; std::string reason; uint64_t epoch = 0, until = 0; };
    using Clock = std::function<uint64_t()>;
    // longest, ms: an offer for more is one for so much. It is the configuration's; the default is a proposal, no design number.
    Lease(uint64_t epoch, Clock clock, uint64_t longest = 60000) : epoch_(epoch), longest_(longest), clock_(std::move(clock)) {}

    // What is so now.
    void foreground(std::optional<Bound> native);  // what the dial is for without her
    void available(const std::string& capability, bool there);
    void lock(bool on);       // the person keeps the dial for what is in front
    void turning(bool on);    // a hand is on it
    void call(bool on);
    void profile(const std::string& id);
    void session(const std::string& nina);  // empty: her process is away

    Answer offer(const DialOffer& offer);
    void over(const std::string& id);  // done, or the person cancelled it

    struct Now { std::optional<Bound> bound; bool nina = false; uint64_t revision = 0; };  // a turn names the revision it was made at
    Now now();

private:
    void settle();
    void end();
    void done(const std::string& id);
    bool has(const Bound& b) const { const auto at = there_.find(b.capability); return at != there_.end() && at->second; }

    const uint64_t epoch_, longest_;
    Clock clock_;
    std::optional<Bound> native_;
    std::map<std::string, bool> there_;
    std::string profile_, session_;
    bool locked_ = false, turning_ = false, call_ = false;
    std::optional<DialOffer> lent_;
    std::map<std::string, uint64_t> done_;  // ids, by when they ended; a bounded number
    uint64_t ended_ = 0;
    Now said_;
};

}  // namespace ivx::experience
