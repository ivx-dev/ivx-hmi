#pragma once

// What an Experience was asked, and what it answered, as lines: for the rules, which are held to it
// (rules/README.md). For tests: it is in front of the implementation, changes nothing, and writes to the file that
// EXPERIENCE_CASES names; without that it writes nothing.
//
// A line is fields with a tab between them: its name, the number of the case (two can run at once), and for an input
// the time in ms and its values. After an input each `decision` that was published, then `record` when that has
// changed: an input with no `record` after it has changed nothing.

#include "Experience.h"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <utility>

namespace ivx::experience {

template <class Implementation>
class Recorder final : public Experience {
public:
    using Clock = std::function<uint64_t()>;
    explicit Recorder(Clock clock = {}) : clock_(std::move(clock)), inner_(clock_) { line("case", {test_()}); }

    // The cases that begin from here on are of this test.
    static void of(const std::string& test) { test_() = test; }

    std::string name() const override { return inner_.name(); }
    void connect(DecisionSink decisions, ProjectionSink projections) override {
        inner_.connect([this, decisions = std::move(decisions)](const Decision& d) {
            line("decision", {n(d.decision), n(d.request), status(d.status), kind(d.kind), d.target, d.feature, d.reason, d.section});
            if (decisions) decisions(d);
        }, std::move(projections));
        record();
    }
    void registry(const RegistryInput& in) override {
        Fields f{n(in.revision)};
        for (const auto& x : in.features) {
            f.insert(f.end(), {x.id, n(x.generation), x.eligibility == Eligibility::Eligible ? "eligible" : x.eligibility == Eligibility::Disabled ? "disabled" : "failed",
                               n(x.presentations.size())});
            for (const auto& p : x.presentations) f.insert(f.end(), {p.id, p.kind});
        }
        input("registry", f);
        inner_.registry(in);
        record();
    }
    Decision submit(const Intent& i) override {
        input("submit", {n(i.request), i.origin, kind(i.kind), i.target, n(i.personaVisible), n(i.epoch), i.record ? n(*i.record) : "-"});
        return record(inner_.submit(i));
    }
    void feedback(const Feedback& f) override {
        input("feedback", {n(f.decision), n(f.epoch), n(f.generation), f.outcome == Outcome::Applied ? "applied" : "failed",
                           f.presentation ? "is" : "-", f.presentation.value_or(""), n(f.personaVisible), n(f.layoutRevision)});
        inner_.feedback(f);
        record();
    }
    Projection projection() const override { return inner_.projection(); }
    void audio(const AudioObservation& o) override { inner_.audio(o); }  // no card moves for it: not recorded
    void active(const std::string& feature, std::optional<bool> goesOn) override {
        input("active", {feature, goesOn ? *goesOn ? "goes" : "ended" : "unknown"});
        inner_.active(feature, goesOn);
        record();
    }
    Decision claim(const Claim& c) override {
        input("claim", {c.id, n(c.number), n(c.epoch), c.feature, n(c.ended)});
        return record(inner_.claim(c));
    }
    void use(const std::string& feature) override {
        input("use", {feature});
        inner_.use(feature);
        record();
    }
    void call(bool hasScreen) override {
        input("call", {n(hasScreen)});
        inner_.call(hasScreen);
        record();
    }
    void car(Car state) override {
        input("car", {state == Car::Parked ? "parked" : state == Car::Ready ? "ready" : state == Car::Driving ? "driving" : "unknown"});
        inner_.car(state);
        record();
    }
    void tick() override {
        input("tick", {});
        inner_.tick();
        record();
    }

private:
    using Fields = std::vector<std::string>;
    static std::string& test_() {
        static std::string test = "test";
        return test;
    }
    static std::ofstream* out() {
        static const auto file = [] {
            const char* path = std::getenv("EXPERIENCE_CASES");
            return path ? std::make_unique<std::ofstream>(path) : nullptr;
        }();
        return file.get();
    }
    static std::string n(uint64_t x) { return std::to_string(x); }
    static std::string status(DecisionStatus s) { return s == DecisionStatus::Pending ? "pending" : s == DecisionStatus::Denied ? "denied" : "done"; }
    static std::string kind(IntentKind k) {
        static const char* const names[] = {"select", "home", "persona", "next", "previous", "dock", "close", "settings"};
        return names[size_t(k)];
    }
    void line(const char* what, const Fields& fields) const {
        if (!out()) return;
        *out() << what << '\t' << number_;
        for (auto f : fields) {
            for (auto& c : f) if (c == '\t' || c == '\n') c = ' ';
            *out() << '\t' << f;
        }
        *out() << '\n';
    }
    void input(const char* what, Fields fields) {
        if (!out()) return;
        fields.insert(fields.begin(), n(now()));
        line(what, fields);
    }
    void record() {
        if (!out()) return;
        const auto p = inner_.projection();
        static const char* const dials[] = {"none", "home", "card", "settings"};
        Fields f{n(p.epoch), n(p.record), p.pending ? n(*p.pending) : "-", p.settings ? "settings" : "-", p.call ? "call" : "-", dials[size_t(p.dials)]};
        for (const auto& c : p.stack) f.insert(f.end(), {c.feature, c.nina ? "nina" : "person", c.up ? "up" : "docked"});
        if (f == last_) return;
        line("record", f);
        last_ = f;
    }
    Decision record(Decision d) {
        record();
        return d;
    }
    uint64_t now() const {
        using namespace std::chrono;
        return clock_ ? clock_() : uint64_t(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
    }

    static uint64_t next() {
        static uint64_t number = 0;
        return ++number;
    }

    const uint64_t number_ = next();
    Clock clock_;
    Implementation inner_;
    Fields last_;
};

}  // namespace ivx::experience
