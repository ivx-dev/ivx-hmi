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

// Three recorded runs of 22 December 2026, emulator: '<' AUD's command, '>' a change.
struct Event { char kind; double t; uint64_t node; Property p; double value; };

int secondWriter() {
    constexpr auto Mute = Property::StreamMute;
    constexpr auto Gain = Property::StreamGain;
    auto replay = [](const std::vector<Event>& events) {
        Writers w;
        for (const auto& e : events)
            e.kind == '<' ? w.command(e.node, e.p, e.value) : w.change(e.t, e.node, e.p, e.value);
        return w;
    };
    // The tool alone, before AUD waited for the hook: its mute came after AUD's unmute.
    const Writers alone = replay({{'<', .113, 178, Mute, 1}, {'<', .113, 183, Mute, 1}, {'<', .113, 178, Mute, 0},
                                  {'>', .118, 178, Mute, 1}, {'>', .118, 183, Mute, 1}, {'>', .118, 178, Mute, 0},
                                  {'<', .123, 178, Mute, 0}, {'>', .123, 178, Mute, 1}, {'>', .128, 178, Mute, 0}});
    CHECK(alone.others().size() == 1 && alone.others()[0].find("0.123 node=178") == 0 && alone.hook().empty());
    // The hook first, however late: that is how a stream is born.
    const Writers born = replay({{'>', 1.7, 178, Mute, 1}, {'<', 1.7, 178, Mute, 0}, {'>', 1.71, 178, Mute, 0}});
    CHECK(born.others().empty() && born.hook().size() == 1);
    // AUD's command may be noted before the watcher tells of the hook's mute.
    CHECK(replay({{'<', .1, 178, Mute, 0}, {'>', .1, 178, Mute, 1}, {'>', .11, 178, Mute, 0}}).others().empty());
    // A stream seen already muted: AUD unmutes it, then somebody mutes it.
    CHECK(replay({{'<', .1, 178, Mute, 0}, {'>', .1, 178, Mute, 0}, {'>', .2, 178, Mute, 1}}).others().size() == 1);
    // ivx-audiod beside it, everything audible in the end: it muted the prompt again.
    const Writers quiet = replay({{'<', .010, 185, Mute, 1}, {'<', .015, 187, Mute, 1}, {'>', .015, 185, Mute, 1},
                                  {'>', .015, 187, Mute, 1}, {'<', .015, 185, Mute, 0}, {'<', .020, 185, Mute, 0},
                                  {'>', .020, 185, Mute, 0}, {'>', .020, 185, Mute, 1}, {'>', .025, 185, Mute, 0},
                                  {'<', 2.057, 185, Gain, .25}, {'<', 2.062, 187, Mute, 0}, {'>', 2.062, 185, Gain, .25},
                                  {'<', 2.067, 187, Mute, 0}, {'>', 2.067, 187, Mute, 0}, {'>', 2.067, 187, Mute, 1},
                                  {'>', 2.073, 187, Mute, 0}, {'<', 3.098, 185, Gain, 1}, {'<', 3.098, 187, Mute, 1},
                                  {'>', 3.103, 185, Gain, 1}, {'>', 3.103, 187, Mute, 1}});
    CHECK(quiet.others().size() == 2 && quiet.others()[0].find("0.020 node=185") == 0 && quiet.others()[1].find("2.067 node=187") == 0);
    // The same, and the radio stays muted: a second mute just after the first.
    const Writers silent = replay({{'<', .009, 185, Mute, 1}, {'>', .014, 185, Mute, 1}, {'<', .014, 185, Mute, 0},
                                   {'<', .020, 185, Mute, 0}, {'>', .020, 185, Mute, 0}, {'>', .020, 185, Mute, 1},
                                   {'>', .025, 185, Mute, 0}, {'>', .035, 185, Mute, 1}});
    CHECK(silent.others().size() == 2 && silent.others()[1].find("0.035 node=185") == 0);
    CHECK(silent.others({178}).empty() && silent.hook().empty());  // a stream not judged
    CHECK(replay({{'>', .1, 9, Mute, 0}}).others().size() == 1);  // the hook never unmutes
    // A gain is never the hook's; a command that changed nothing excuses nothing later.
    CHECK(replay({{'>', .1, 9, Gain, .5}}).others().size() == 1 && replay({{'>', .1, 9, Gain, .7}}).others().size() == 1);
    CHECK(replay({{'<', .1, 9, Gain, .5}, {'<', .2, 9, Gain, 1}, {'>', .3, 9, Gain, 1}, {'>', .4, 9, Gain, .5}}).others().size() == 1);
    std::printf("PASS another writer is seen though it writes the values AUD writes; the hook's mute is one too, unless it is the stream's first\n");
    return 0;
}

}  // namespace

int main() { return tonesDoNotLeak() + roleLoopbacks() + secondWriter(); }
