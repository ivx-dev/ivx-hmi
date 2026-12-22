#pragma once

// The parts of aud-graph-check that need no graph, so that a host test covers
// them: the tone meter's block and level, and the verdict on the role loopbacks.

#include "PipeWire.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace ivx::audio::check {

constexpr int Rate = 48000;
constexpr double RadioHz = 440, PromptHz = 880, Amplitude = 0.5;

// 50 ms: 22 whole cycles of 440 Hz and 44 of 880 Hz. With a block that is not a
// whole number of cycles of both, the prompt leaks into the radio's bin, and a
// quiet radio reads too loud (x0.169 instead of x0.125 at a fifth of the level).
constexpr size_t BlockFrames = Rate / 20;

// Amplitude of one frequency in a block (Goertzel), as a sine's peak.
inline double level(const std::vector<float>& x, double hz) {
    const double w = 2 * M_PI * hz / Rate, c = 2 * std::cos(w);
    double s1 = 0, s2 = 0;
    for (float v : x) {
        const double s = v + c * s1 - s2;
        s2 = s1;
        s1 = s;
    }
    const double power = s1 * s1 + s2 * s2 - c * s1 * s2;
    return 2 * std::sqrt(std::max(power, 0.0)) / double(x.size());
}

// AGL's role loopbacks: every application's sound passes through one pair. AUD
// never writes them, so a volume other than 1.0 or a mute there, at any time in
// the run, is another writer's (WirePlumber's own role policy ducks and mutes here).
class RoleLoopbacks {
public:
    static bool is(const std::string& name) {
        return name.rfind("output.loopback.sink.role.", 0) == 0 || name.rfind("input.loopback.sink.role.", 0) == 0;
    }
    // Takes a node's state; returns the line to log when it is, or was, touched.
    std::string see(const PlumbingNode& n) {
        if (!is(n.name)) return {};
        const bool touched = std::fabs(n.volume - 1.0) > 1e-3 || n.muted;
        bool& was = touched_[n.node];
        const bool worth = touched || was;
        was = touched;
        if (!worth) return {};
        char line[256];
        std::snprintf(line, sizeof line, "node=%llu %s volume=%.4f mute=%d", (unsigned long long)n.node, n.name.c_str(),
                      n.volume, n.muted ? 1 : 0);
        if (touched) writers_.push_back(line);
        return line;
    }
    size_t seen() const { return touched_.size(); }
    // What stands against "nobody else writes here". Having seen no loopback at all is
    // no evidence (renamed, or no policy graph), unless the caller says there is none.
    std::vector<std::string> problems(bool noneExpected) const {
        auto all = writers_;
        if (!seen() && !noneExpected) all.push_back("no role loopback seen: nothing was watched (--no-role-loopbacks if the graph has none)");
        return all;
    }
    const std::vector<std::string>& writers() const { return writers_; }

private:
    std::map<uint64_t, bool> touched_;  // by serial: every role loopback seen, and whether it is off 1.0 now
    std::vector<std::string> writers_;
};

// Whose is each change on a stream or the master? AUD's if AUD asked for that value
// after the last change it asked for: every command explains one change, in order.
// That AUD wrote the same value at some other time proves nothing: another policy
// writes the same mutes and gains (ivx-audiod beside this tool did, unnoticed).
//
// One change is expected from outside: the session manager's hook mutes each new
// stream once, and may come after AUD's unmute. Only near the stream's beginning.
class Writers {
public:
    static constexpr double HookWindow = 1.0;  // seconds from the node's first event

    void command(double t, uint64_t node, Property p, double value) {
        first_.emplace(node, t);
        asked_[{node, p}].push_back(value);
    }
    void change(double t, uint64_t node, Property p, double value) {
        const double since = t - first_.emplace(node, t).first->second;
        auto& asked = asked_[{node, p}];
        for (size_t i = 0; i < asked.size(); ++i)
            if (std::fabs(asked[i] - value) < 1e-3) {
                asked.erase(asked.begin(), asked.begin() + long(i) + 1);  // the earlier ones made no change
                return;
            }
        char line[160];
        std::snprintf(line, sizeof line, "%.3f node=%llu %s=%.4f", t, (unsigned long long)node, name(p), value);
        if (p == Property::StreamMute && value > 0.5 && since <= HookWindow && hooked_.insert(node).second)
            hook_.push_back({node, line});
        else
            others_.push_back({node, line});
    }
    // For these nodes only, or for all.
    std::vector<std::string> others(const std::set<uint64_t>& nodes = {}) const { return of(others_, nodes); }
    std::vector<std::string> hook(const std::set<uint64_t>& nodes = {}) const { return of(hook_, nodes); }

private:
    std::map<uint64_t, double> first_;
    std::map<std::pair<uint64_t, Property>, std::vector<double>> asked_;  // not yet seen on the graph
    std::set<uint64_t> hooked_;
    using Lines = std::vector<std::pair<uint64_t, std::string>>;
    Lines others_, hook_;

    static std::vector<std::string> of(const Lines& lines, const std::set<uint64_t>& nodes) {
        std::vector<std::string> out;
        for (const auto& [node, line] : lines)
            if (nodes.empty() || nodes.count(node)) out.push_back(line);
        return out;
    }
};

}  // namespace ivx::audio::check
