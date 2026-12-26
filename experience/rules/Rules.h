#pragma once

// The rules of rules/experience.llp under a plain C++ host: one request with its readings, run to rest, the answer.
// One thread at a time. A fault of the engine is an exception: it is the host's or the image's mistake, not an answer.

#include "metis_rt.h"

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace ivx::experience {

class Rules {
public:
    using Atoms = std::vector<std::string>;
    struct Answer {
        Atoms fired;          // the rules, with what they were about
        bool denied = false;  // a rule said so, or no rule took the request
        bool kept = false;
        Atoms said;           // what else the rules concluded: dials(card), typing; of the pane shows(F,S), why(R), moved, in_middle(F)
        bool taken = false;   // a rule took the request
        size_t could = 0;     // how many rules could fire at once, at any step: more than one would be a draw
    };

    explicit Rules(const std::string& image) : rt_(metis_rt_new(), &metis_rt_free) {
        ok(metis_rt_load(rt(), image.c_str(), nullptr, 0, nullptr, 0));
        ok(metis_rt_seed(rt(), 1));
    }

    // A plugin arrives, shut; it leaves when nothing of it is open.
    void arrives(const std::string& feature) { ok(metis_rt_member(rt(), "feature", feature.c_str())); }
    void leaves(const std::string& feature) { ok(metis_rt_member_leave(rt(), feature.c_str())); }

    // A reading that is put twice counts twice, and a request that no rule took would fire later: so both are taken
    // away here, always.
    Answer ask(const std::string& request, const Atoms& readings) {
        Atoms in{"+" + request}, out;
        for (const auto& r : readings) in.push_back("+" + r), out.push_back("-" + r);
        put(in);
        Answer a;
        for (metis_rt_step_result result;;) {
            size_t could = 0;
            ok(metis_rt_enabled(rt(), nullptr, nullptr, 0, &could));
            a.could = std::max(a.could, could);
            metis_rt_event event;
            ok(metis_rt_step(rt(), &result, &event));
            if (result != METIS_RT_FIRED) break;
            a.fired.push_back(event.name);
            if (a.fired.size() > Most) throw std::runtime_error("the rules do not come to rest: " + request);
        }
        a.taken = true;
        for (const auto& atom : state()) {
            const bool denied = begins(atom, "denied("), kept = begins(atom, "kept("), left = atom == request;
            const bool said = !left && (begins(atom, "dials(") || atom == "dials_none" || atom == "typing" || atom == "no_typing" || begins(atom, "shows(") ||
                                        atom == "shows_none" || begins(atom, "in_middle(") || begins(atom, "to_middle(") || begins(atom, "why(") || atom == "moved" || atom == "unmoved" || atom == "to_pane");
            a.denied |= denied || left;
            a.kept |= kept;
            a.taken &= !left;
            if (said) a.said.push_back(atom);
            if (denied || kept || left || said) out.push_back("-" + atom);
        }
        put(out);
        return a;
    }

    // As it was when the snapshot was taken: a decision that did not come to be.
    std::string snapshot() const {
        size_t n = 0;
        metis_rt_snapshot(rt(), nullptr, 0, &n);
        std::string s(n + 1, 0);
        ok(metis_rt_snapshot(rt(), s.data(), s.size(), &n));
        s.resize(n);
        return s;
    }
    void restore(const std::string& snapshot) { ok(metis_rt_restore(rt(), snapshot.c_str())); }

    Atoms state() const {
        const metis_rt_count* counts = nullptr;
        size_t n = 0;
        ok(metis_rt_counts(rt(), &counts, &n));
        Atoms atoms;
        for (size_t i = 0; i < n; ++i) atoms.insert(atoms.end(), size_t(std::max<long long>(0, counts[i].n)), counts[i].atom);
        std::sort(atoms.begin(), atoms.end());
        return atoms;
    }
    // All of the lines, or none: "+up(radio)", "-front(home)".
    void put(const Atoms& lines) {
        std::vector<const char*> p;
        for (const auto& l : lines) p.push_back(l.c_str());
        ok(metis_rt_do(rt(), p.data(), p.size(), nullptr));
    }

private:
    static constexpr size_t Most = 20;  // one request is one rule, or a few in a row for the pane
    static bool begins(const std::string& s, const char* with) { return s.rfind(with, 0) == 0; }
    metis_rt* rt() const { return rt_.get(); }
    void ok(metis_rt_status s) const {
        if (s != METIS_RT_OK) throw std::runtime_error(std::string("rules: ") + metis_rt_error(rt()));
    }
    std::unique_ptr<metis_rt, decltype(&metis_rt_free)> rt_;
};

}  // namespace ivx::experience
