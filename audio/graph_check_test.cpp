// The parts of aud-graph-check that need no graph (GraphCheck.h).

#include "GraphCheck.h"

#include <cstdio>
#include <cstdlib>

using namespace ivx::audio;
using namespace ivx::audio::check;

#define CHECK(c)                                                    \
    do {                                                            \
        if (!(c)) {                                                 \
            std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); \
            std::exit(1);                                           \
        }                                                           \
    } while (0)

namespace {

std::vector<float> block(double radio, double prompt, double phase) {
    std::vector<float> x(BlockFrames);
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = float(radio * std::sin(2 * M_PI * RadioHz * double(i) / Rate + phase) +
                     prompt * std::sin(2 * M_PI * PromptHz * double(i) / Rate + 2.1 * phase));
    return x;
}

int tonesDoNotLeak() {
    // The altered run's levels: the radio ducked at a fifth of its level under a full prompt.
    const double quiet = Amplitude * 0.2 * 0.125;
    for (double phase = 0; phase < 6.3; phase += 0.1) {
        const auto x = block(quiet, Amplitude, phase);
        CHECK(std::fabs(level(x, RadioHz) - quiet) < 0.01 * quiet);
        CHECK(std::fabs(level(x, PromptHz) - Amplitude) < 0.01 * Amplitude);
        CHECK(level(block(Amplitude, 0, phase), PromptHz) < 1e-3);
    }
    std::printf("PASS the tones do not leak into each other's bin, at any phase\n");
    return 0;
}

int roleLoopbacks() {
    RoleLoopbacks roles;
    CHECK(roles.problems(false).size() == 1 && roles.problems(true).empty());  // none seen proves nothing
    CHECK(roles.see({56, "output.loopback.sink.role.multimedia", 1.0, false}).empty());
    CHECK(roles.see({57, "input.loopback.sink.role.multimedia", 1.0, false}).empty());
    CHECK(roles.see({53, "eq-sink", 0.3, true}).empty());  // plumbing, but no role loopback
    CHECK(roles.seen() == 2 && roles.writers().empty() && roles.problems(false).empty());
    CHECK(!roles.see({56, "output.loopback.sink.role.multimedia", 0.2, false}).empty());  // AGL's built-in duck
    CHECK(roles.writers().size() == 1 && roles.writers()[0].find("role.multimedia volume=0.2000") != std::string::npos);
    CHECK(!roles.see({56, "output.loopback.sink.role.multimedia", 1.0, false}).empty());  // its end is logged
    CHECK(roles.writers().size() == 1);  // and the duck is not forgotten
    CHECK(!roles.see({57, "input.loopback.sink.role.multimedia", 1.0, true}).empty());
    CHECK(roles.writers().size() == 2 && roles.seen() == 2 && roles.problems(true).size() == 2);
    std::printf("PASS a role loopback off 1.0, or muted, at any time is another writer\n");
    return 0;
}

}  // namespace

int main() { return tonesDoNotLeak() + roleLoopbacks(); }
