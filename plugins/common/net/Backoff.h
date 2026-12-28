#pragma once

#include <algorithm>
#include <cstdint>
#include <random>

namespace ivx::net {

// How soon a service that did not answer is asked again (the owner, 28 December 2026, of a car that started with no
// internet: "it doesnt see and doesnt retry services"): a second after the first failure, twice as long after each
// failure in a row, never more than a minute, each wait 0.8 to 1.2 times its own so that the plugins of one car, and
// many cars after one outage, do not all ask in the same second. A no of the service (403, 429, a sign-in it does not
// take) is not this: each plugin keeps its own longer wait for those. A change of the network asks at once (NetWatch).
inline constexpr int64_t RetryFirst = 1000, RetryMost = 60'000;  // ms

inline double randomJitter() {
    thread_local std::mt19937 g{std::random_device{}()};
    return std::uniform_real_distribution<double>(0.8, 1.2)(g);
}
inline double (*retryJitter)() = randomJitter;  // a test's own: 1

// The wait after `failures` in a row (1 or more), in ms.
inline int64_t retryWaitMs(int failures) {
    int64_t d = RetryFirst;
    for (int i = 1; i < failures && d < RetryMost; ++i) d *= 2;
    return int64_t(double(std::min(d, RetryMost)) * retryJitter());
}

// The same in whole seconds, at least one.
inline int64_t retryWait(int failures) { return std::max<int64_t>(1, (retryWaitMs(failures) + 500) / 1000); }

}  // namespace ivx::net
