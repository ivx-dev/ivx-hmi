// L8 contract tests (Foundation v0.1 §7, L8-P01/P03/P04/P05) against the
// reference implementation, with no Qt at all. The same tests are meant to run
// against a Metis Director adapter before ownership switches to it.
#include "Recorder.h"
#include "Reference.h"
#include <cstdio>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); return 1; } } while (0)

using namespace ivx::experience;

static Feature feature(const std::string& id, uint64_t gen = 1, Eligibility e = Eligibility::Eligible) {
    return {id, gen, e, Readiness::Idle, {}, {{id + ".full", "full"}, {id + ".card", "card"}}};
}

int main() {
    Recorder<Reference>::of("reference");
    Recorder<Reference> l8;
    std::vector<Decision> published;
    Projection seen;
    l8.connect([&](const Decision& d) { published.push_back(d); }, [&](const Projection& p) { seen = p; });
    uint64_t request = 0;
    auto select = [&](const std::string& target) {
        return l8.submit({++request, "launcher", IntentKind::Select, target, true, seen.epoch});
    };
    auto applied = [&](const Decision& d) {
        l8.feedback({d.decision, d.epoch, d.generation, Outcome::Applied, d.target, d.personaVisible, 1, {}});
    };

    // L8-P01: starts at Home with Nina expanded; nothing pending.
    CHECK(seen.applied.empty() && seen.desired.empty() && !seen.pending && seen.desiredPersona && seen.appliedPersona);
    l8.registry({1, {feature("radio"), feature("receiver"), feature("off", 1, Eligibility::Disabled)}});

    // Unknown, disabled and non-selectable targets are denied; Home stays.
    CHECK(select("camera.full").status == DecisionStatus::Denied);
    CHECK(select("off.full").status == DecisionStatus::Denied && seen.status == "off is disabled");
    CHECK(select("radio.card").status == DecisionStatus::Denied);
    CHECK(seen.applied.empty() && !seen.pending);

    // L8-P03: pending until the matching acknowledgement; then applied.
    const auto radio = select("radio.full");
    CHECK(radio.status == DecisionStatus::Pending && radio.feature == "radio" && radio.generation == 1);
    CHECK(seen.pending == radio.decision && seen.desired == "radio.full" && seen.applied.empty());
    l8.feedback({radio.decision + 100, 0, 1, Outcome::Applied, "radio.full", true, 1, {}});  // foreign
    CHECK(seen.ignored == 1 && seen.applied.empty());
    applied(radio);
    CHECK(seen.applied == "radio.full" && !seen.pending && seen.activity == "activity:radio");

    // Home does not stop the activity.
    const auto home = l8.submit({++request, "launcher", IntentKind::Home, {}, true, seen.epoch});
    CHECK(home.mode == Mode::Home && seen.pending == home.decision);
    applied(home);
    CHECK(seen.applied.empty() && seen.activities == std::vector<std::string>{"activity:radio"});

    // Rapid selection: the newer decision fences the older; its late ack is ignored.
    const auto first = select("receiver.full");
    const auto second = select("radio.full");
    CHECK(seen.pending == second.decision);
    applied(first);
    CHECK(seen.ignored == 2 && seen.applied.empty());
    applied(second);
    CHECK(seen.applied == "radio.full");

    // Failure keeps the valid applied presentation.
    const auto failing = select("receiver.full");
    l8.feedback({failing.decision, failing.epoch, failing.generation, Outcome::Failed, {}, true, 1, "QML error"});
    CHECK(seen.applied == "radio.full" && seen.desired == "radio.full" && seen.status == "QML error");

    // L8-P04: a generation change fences a pending decision...
    const auto pending = select("receiver.full");
    l8.registry({2, {feature("radio"), feature("receiver", 2), feature("off", 1, Eligibility::Disabled)}});
    CHECK(!seen.pending && seen.desired == "radio.full");
    applied(pending);
    CHECK(seen.applied == "radio.full" && seen.ignored == 3);
    // ...and removal of the applied feature selects Home, ending its activity.
    published.clear();
    l8.registry({3, {feature("receiver", 2)}});
    CHECK(published.size() == 1 && published[0].mode == Mode::Home);
    CHECK(!seen.appliedValid && seen.applied == "radio.full" && seen.desired.empty());
    CHECK(seen.pending == published[0].decision && seen.activity.empty());
    CHECK(seen.status == "radio was removed" && seen.activities.empty());
    applied(published[0]);
    CHECK(!seen.pending && seen.appliedValid && seen.applied.empty());
    // A failed feature is not selectable; its acknowledgement for an old generation is ignored.
    const auto again = select("receiver.full");
    l8.registry({4, {{"receiver", 3, Eligibility::Failed, Readiness::Idle, "Backend crashed", {{"receiver.full", "full"}}}}});
    CHECK(!seen.pending && seen.status == "receiver: Backend crashed");
    applied(again);
    CHECK(seen.applied.empty());
    CHECK(select("receiver.full").reason == "receiver has failed: Backend crashed");

    // L8-P05: Nina visibility is independent of the presentation; it fences nothing.
    l8.registry({5, {feature("radio", 4)}});
    const auto shown = select("radio.full");
    const auto hide = l8.submit({++request, "launcher", IntentKind::Persona, {}, false, seen.epoch});
    CHECK(seen.pending == shown.decision && !seen.desiredPersona && seen.appliedPersona);
    l8.feedback({hide.decision, hide.epoch, 0, Outcome::Applied, {}, false, 2, {}});
    CHECK(!seen.appliedPersona && seen.pending == shown.decision);
    applied(shown);
    CHECK(seen.applied == "radio.full" && !seen.appliedPersona);
    const auto restore = l8.submit({++request, "mic", IntentKind::Persona, {}, true, seen.epoch});
    l8.feedback({restore.decision, restore.epoch, 0, Outcome::Applied, {}, true, 3, {}});
    CHECK(seen.appliedPersona && seen.applied == "radio.full");

    // Session and decision identity are independent of projection revisions.
    const auto epoch = seen.epoch;
    const auto revision = seen.revision;
    Recorder<Reference> replacement;
    const auto foreign = replacement.projection().epoch;
    CHECK(epoch != foreign);
    const auto keep = l8.submit({++request, "launcher", IntentKind::Home, {}, true, epoch});
    CHECK(l8.submit({++request, "launcher", IntentKind::Select, "radio.full", true, foreign}).status
          == DecisionStatus::Denied);
    CHECK(seen.epoch == epoch && seen.revision > revision && seen.pending == keep.decision);
    const auto ignored = seen.ignored;
    l8.feedback({keep.decision, foreign, 0, Outcome::Applied, std::string(), true, 4, {}});
    l8.feedback({keep.decision, epoch, 0, Outcome::Applied, "radio.full", true, 4, {}});
    CHECK(seen.ignored == ignored + 2 && seen.pending == keep.decision && seen.applied == "radio.full");
    l8.feedback({keep.decision, epoch, 0, Outcome::Applied, std::nullopt, true, 4, {}});
    CHECK(seen.pending == keep.decision && seen.applied == "radio.full");
    applied(keep);

    const auto next = select("radio.full");
    l8.registry({4, {}});  // older and duplicate registries cannot invalidate this selection
    l8.registry({5, {}});
    l8.feedback({next.decision, foreign, next.generation, Outcome::Applied, next.target, true, 4, {}});
    l8.feedback({next.decision, epoch, next.generation, Outcome::Applied, "receiver.full", true, 4, {}});
    l8.feedback({next.decision, epoch, next.generation + 1, Outcome::Applied, next.target, true, 4, {}});
    CHECK(seen.ignored == ignored + 6 && seen.pending == next.decision && seen.applied.empty());
    const auto minimize = l8.submit({++request, "persona", IntentKind::Persona, {}, false, epoch});
    l8.feedback({minimize.decision, foreign, 0, Outcome::Applied, {}, false, 5, {}});
    l8.feedback({minimize.decision, epoch, 0, Outcome::Applied, {}, true, 5, {}});
    CHECK(seen.pendingPersona == minimize.decision && seen.appliedPersona && seen.pending == next.decision);
    applied(next);
    l8.feedback({minimize.decision, epoch, 0, Outcome::Applied, "radio.full", false, 5, {}});
    CHECK(!seen.pendingPersona && !seen.appliedPersona && seen.applied == "radio.full");
    CHECK(seen.layoutRevision == 5 && seen.epoch == epoch);

    // Invalidation starts a Home transaction. A failed or delayed Home
    // acknowledgement cannot manufacture a confirmed presentation.
    published.clear();
    l8.registry({6, {feature("radio", 5)}});
    CHECK(published.size() == 1 && published[0].kind == IntentKind::Home);
    const auto fallback = published[0];
    CHECK(!seen.appliedValid && seen.applied == "radio.full" && seen.activities.empty());
    CHECK(seen.desired.empty() && seen.pending == fallback.decision);
    l8.feedback({fallback.decision, epoch, 0, Outcome::Failed, {}, false, 5, "Home unavailable"});
    CHECK(!seen.appliedValid && !seen.pending && seen.status == "Home unavailable");
    CHECK(published.size() == 1);
    const auto retry = l8.submit({++request, "launcher", IntentKind::Home, {}, false, epoch});
    applied(fallback);
    CHECK(!seen.appliedValid && seen.pending == retry.decision);
    applied(retry);
    CHECK(seen.appliedValid && seen.applied.empty() && !seen.pending && !seen.appliedPersona);
    {   // Observed audio (IVX-AUD §19.2): independent of visual attention, never a
        // decision; a stale delta is ignored, a snapshot replaces.
        Recorder<Reference> l;
        std::vector<Decision> made;
        Projection p;
        l.connect([&](const Decision& d) { made.push_back(d); }, [&](const Projection& q) { p = q; });
        AudioObservation o;
        o.epoch = 3;
        o.revision = 10;
        o.streams = {{"radio", "media", true, 0.65}, {"navigation", "navigation", false, 0}};
        l.audio(o);
        CHECK(p.audible == std::vector<std::string>{"activity:radio"} && p.applied.empty() && made.empty());
        CHECK(p.audioEpoch == 3 && p.audioRevision == 10);
        o.revision = 9;
        o.streams = {};
        l.audio(o);  // older delta in the same epoch: ignored
        CHECK(p.audible == std::vector<std::string>{"activity:radio"});
        o.snapshot = true;
        l.audio(o);  // a snapshot replaces, whatever its revision
        CHECK(p.audible.empty() && p.audioRevision == 9 && made.empty());
    }
    std::puts("PASS observed audio: independent of the applied presentation, no decision, stale deltas ignored");
    std::puts("PASS stable session, ordered registry, independent acknowledgements and invalidated Home");
    std::puts("PASS L8 reference: Home, selection, fencing, failure, removal, generation, persona");
    return 0;
}
