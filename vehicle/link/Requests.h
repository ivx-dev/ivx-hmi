#pragma once

// What was asked of the vehicle, and what came of it. Only the vehicle says that something is done, by reporting it: that a
// request was handed on says nothing. Plain C++: no gRPC, no clock of its own. The names are the caller's: one for each
// setting. Of two requests for one setting the last one counts.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ivx::vehicle {

class Requests {
public:
    using Time = std::chrono::steady_clock::time_point;
    // NotSeen: not reported in time; it may still come. Overtaken: something else was set, meanwhile or later.
    enum class Phase { None, Asked, Confirmed, Refused, NotSeen, Overtaken };

    // `seen`: how long the vehicle has to report it. `same`: nearer than this is the same value.
    explicit Requests(std::chrono::milliseconds seen = std::chrono::seconds(3), float same = 0.05f) : seen_(seen), same_(same) {}

    // What is set now, or will be when all goes well: a step is made from there.
    std::optional<float> ahead(const std::string& name, std::optional<float> reported) const {
        const auto one = all_.find(name);
        return one != all_.end() && one->second.phase == Phase::Asked ? std::optional(one->second.wanted) : reported;
    }

    // Asked for; its number is for handing it on.
    uint32_t ask(const std::string& name, float wanted, std::optional<float> reported, Time now) {
        auto& r = all_[name];
        // What the vehicle may still report before ours, and is nobody's hand: what is set now, and what was asked just before.
        if (r.phase != Phase::Asked && r.phase != Phase::NotSeen) r.earlier.clear();
        else r.earlier.push_back(r.wanted);
        if (reported) r.earlier.push_back(*reported);
        r.number = ++number_;
        r.wanted = wanted;
        r.handed = false;
        r.phase = Phase::Asked;
        r.until = now + seen_;
        return r.number;
    }

    // What is to be handed on, or nothing: another was asked for since, and only that one is sent.
    std::optional<float> next(const std::string& name, uint32_t number) const {
        const auto one = all_.find(name);
        return one != all_.end() && one->second.number == number ? std::optional(one->second.wanted) : std::nullopt;
    }
    // Handed on, or perhaps: then only the vehicle can say. Not `handed`: it was refused.
    void sent(const std::string& name, uint32_t number, bool handed) {
        const auto one = all_.find(name);
        if (one == all_.end() || one->second.number != number) return;
        if (handed) one->second.handed = true;
        else one->second.phase = Phase::Refused;
    }

    // What the vehicle reports now of each setting; nothing: it does not say. One that is not named is not reported either.
    void settle(const std::vector<std::pair<std::string, std::optional<float>>>& reported, Time now) {
        for (const auto& [name, is] : reported) {
            const auto one = all_.find(name);
            if (one == all_.end() || !is) continue;
            auto& r = one->second;
            const bool open = r.phase == Phase::Asked;
            if (open && !r.handed) continue;  // nothing of it can be seen yet
            if ((open || r.phase == Phase::NotSeen) && same(*is, r.wanted)) r.phase = Phase::Confirmed;
            else if (open && std::none_of(r.earlier.begin(), r.earlier.end(), [&, now = *is](float v) { return same(v, now); })) r.phase = Phase::Overtaken;
            else if (r.phase == Phase::Confirmed && !same(*is, r.wanted)) r.phase = Phase::Overtaken;
        }
        for (auto& [name, r] : all_)
            if (r.phase == Phase::Asked && now >= r.until) r.phase = Phase::NotSeen;
    }

    Phase phase(const std::string& name) const {
        const auto one = all_.find(name);
        return one == all_.end() ? Phase::None : one->second.phase;
    }
    bool open() const {
        return std::any_of(all_.begin(), all_.end(), [](const auto& one) { return one.second.phase == Phase::Asked; });
    }

private:
    struct Request {
        uint32_t number = 0;         // of the last one: what became of an older one is nobody's
        float wanted = 0;
        std::vector<float> earlier;  // the vehicle may still come by there
        bool handed = false;
        Time until;
        Phase phase = Phase::None;
    };
    bool same(float a, float b) const { return std::abs(a - b) < same_; }

    std::chrono::milliseconds seen_;
    float same_;
    std::map<std::string, Request> all_;
    uint32_t number_ = 0;
};

}  // namespace ivx::vehicle
