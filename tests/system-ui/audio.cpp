// AUD-EXP-P01..P06 (IVX-AUD §19.4), host SITL, offscreen: the AUD policy core on
// the simulated backend, wired into the real System UI host with the L8
// reference. Functional fixtures (Radio, a Navigation prompt, a Nina TTS prompt)
// register and request focus from AUD directly; L7's master control goes to AUD
// directly; L8 observes confirmed audio and sends its activity context, both as
// observations. The correlated trace for P03 goes to $OUT/aud-p03-trace.txt.
#include "Shell.h"
#include <QDirIterator>
#include <QGuiApplication>
#include <QTest>
#include <QtQml/qqmlextensionplugin.h>
#include <cmath>
#include <cstdio>

Q_IMPORT_QML_PLUGIN(IVX_SystemUIPlugin)

#define CHECK(condition) do { if (!(condition)) { \
    qCritical() << "Failed at" << __LINE__ << #condition; return 1; \
} } while (false)

using namespace ivx::audio;

namespace {

bool near(double a, double b) { return std::fabs(a - b) < 5e-5; }

// A functional adapter of the fixture kind: its own process identity, its own
// stream in the (simulated) graph, its focus events delivered to it alone.
struct Client {
    ivx::ui::AudioHost& aud;
    ClientId id;
    Registered reg;
    uint64_t node = 0;
    Response lease;
    std::vector<FocusEvent> events;

    Client(ivx::ui::AudioHost& host, uint64_t pid, const std::string& app) : aud(host), id{pid, app} {
        reg = aud.policy().registerStream(id, app);
        node = aud.simulated()->addStream({0, pid, app, "", reg.token, true, 1.0, false});
        aud.listen([this](const FocusEvent& e) { if (e.pid == id.pid) events.push_back(e); });
    }
    Response ask(FocusMode mode, Millis ms = 0, uint64_t correlation = 0) {
        lease = aud.policy().request(id, reg.stream, reg.token, aud.policy().epoch(), mode, ms, correlation);
        return lease;
    }
    Reason release() { return aud.policy().release(id, lease.lease, lease.token, aud.policy().epoch()); }
    LeaseState state() const { return aud.policy().state(lease.lease); }
    bool told(Notice n) const {
        for (const auto& e : events) if (e.lease == lease.lease && e.notice == n) return true;
        return false;
    }
    const StreamView* view() const {
        for (const auto& s : aud.snapshot().streams) if (s.stream == reg.stream) return &s;
        return nullptr;
    }
    double gain() const { return view() ? view()->effectiveGain : -1; }
    Intent intent() const { return view() ? view()->intent : Intent::Stopped; }
};

int indexOf(const QStringList& trace, const QString& needle, int from = 0) {
    for (int i = from; i < trace.size(); ++i) if (trace[i].contains(needle)) return i;
    return -1;
}

}  // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    CHECK(argc == 7);
    const QString out = qEnvironmentVariable("OUT");
    ivx::ui::Shell shell;
    auto& host = shell.host;
    auto& aud = shell.audio;
    CHECK(aud.simulated());
    auto& sim = *aud.simulated();
    auto wait = [&](auto condition, int ms = 4000) { return QTest::qWaitFor(condition, ms); };
    auto item = [&](const QString& name) { return shell.item(name); };
    auto click = [&](const QString& name) {
        auto* i = item(name);
        if (!i || !i->isVisible()) { qCritical() << "no visible" << name; return false; }
        QTest::mouseClick(shell.window, Qt::LeftButton, {}, i->mapToScene(QPointF(i->width() / 2, i->height() / 2)).toPoint());
        return true;
    };
    auto settled = [&] { return sim.queued() == 0; };
    // Every L8 projection, to show what L8 was ever told (no false active grant).
    QList<std::vector<std::string>> audibleSeen;
    QObject::connect(&host, &ivx::ui::PresentationHost::changed, [&] { audibleSeen << host.projection().audible; });
    auto l8Audible = [&](const std::string& activity) {
        const auto a = host.projection().audible;
        return std::find(a.begin(), a.end(), activity) != a.end();
    };
    auto everAudible = [&](const std::string& activity) {
        for (const auto& a : audibleSeen) if (std::find(a.begin(), a.end(), activity) != a.end()) return true;
        return false;
    };
    auto volumeText = [&] { return QString("%1%").arg(qRound(aud.baseGain() * 100)); };  // no control on the screen shows it
    auto step = [&](int by) { return aud.stepVolume(by), true; };

    CHECK(shell.load());
    CHECK(QTest::qWaitForWindowExposed(shell.window));
    CHECK(shell.discover(argv[1], argv[2], argv[3]));
    CHECK(shell.discover(argv[4], argv[5], argv[6]));
    CHECK(wait([&] { return host.card("radio") && item("launcher.receiver"); }));

    // ---- AUD-EXP-P01: independently built and tested (//audio:policy_test,
    // //experience:reference_test); here the typed adapter in the real host.
    CHECK(aud.backendName() == "simulated" && aud.policy().epoch() != 0);
    CHECK(aud.trace().first().contains("backend=simulated (SIMULATED: no audio graph)"));
    {   // Each start has its own service epoch; an unknown backend grants nothing.
        ivx::ui::AudioHost other("pipewire-not-built");
        CHECK(other.policy().epoch() != aud.policy().epoch() && other.policy().epoch() != 0);
        CHECK(other.backendName() == "none" && other.error().contains("pipewire-not-built") && !other.simulated());
        const ClientId c{900, "radio"};
        const auto reg = other.policy().registerStream(c, "radio");
        const auto r = other.policy().request(c, reg.stream, reg.token, other.policy().epoch(), FocusMode::Gain);
        QTest::qWait(700);
        // Nothing reconciles or confirms: the lease is held suspended, never granted.
        CHECK(r.state == LeaseState::Pending && other.policy().state(r.lease) == LeaseState::Suspended);
    }
    {   // The live graph by name: with no daemon there, it says so, keeps trying, grants nothing.
        ivx::ui::AudioHost live("pipewire");
        CHECK(live.backendName() == "pipewire" && live.pipewire() && !live.simulated());
        QTest::qWait(300);
        CHECK(!live.pipewire()->connected() && !live.error().isEmpty());
        CHECK(live.trace().first().contains("backend=pipewire") && !live.trace().first().contains("SIMULATED"));
        const ClientId c{901, "radio"};
        const auto reg = live.policy().registerStream(c, "radio");
        const auto r = live.policy().request(c, reg.stream, reg.token, live.policy().epoch(), FocusMode::Gain);
        QTest::qWait(700);
        CHECK(live.policy().state(r.lease) != LeaseState::Active);
    }
    CHECK(wait([&] { return settled() && near(aud.baseGain(), 0.5); }));
    CHECK(volumeText() == "50%");
    {   // No audio rule in QML: the module's QML never names focus, leases or ducking.
        int files = 0;
        QDirIterator it(":/qt/qml/IVX/SystemUI", {"*.qml"}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            QFile f(it.next());
            CHECK(f.open(QIODevice::ReadOnly));
            QString text;  // code only: comments may explain what the control does not show
            for (const auto& line : QString::fromUtf8(f.readAll()).split('\n'))
                text += line.section("//", 0, 0).toLower() + "\n";
            ++files;
            for (const char* word : {"duck", "lease", "focus", "policy()", "effectivegain", "registerstream"})
                if (text.contains(word)) { qCritical() << f.fileName() << "names" << word; return 1; }
        }
        CHECK(files >= 6);
    }
    std::puts("PASS AUD-EXP-P01 AUD (simulated backend) wired into the System UI host; QML shows confirmed state, no audio rule");

    // ---- IVX-IMP 5, M2: "Native FM/volume independent of Nina". The volume's half: she is not there, then she dies
    // while she speaks. That a hand comes before her (EXP-T19) is not asked here: she has no operation for the volume.
    {
        CHECK(host.projection().audible.empty());
        for (const auto& s : aud.snapshot().streams) CHECK(s.role != "nina");
        Client music(aud, 110, "radio");
        music.ask(FocusMode::Gain);
        CHECK(wait([&] { return music.state() == LeaseState::Active && near(music.gain(), 0.5); }));
        CHECK(step(-1) && step(-1) && wait([&] { return settled() && near(aud.baseGain(), 0.4) && near(music.gain(), 0.4); }));
        Client her(aud, 210, "nina");
        her.ask(FocusMode::GainTransientMayDuck, 8000);
        CHECK(wait([&] { return her.state() == LeaseState::Active && settled() && near(music.gain(), 0.4 * 0.15); }));
        CHECK(step(1) && wait([&] { return settled() && near(aud.baseGain(), 0.45) && near(music.gain(), 0.45 * 0.15); }));
        sim.hold(true);
        CHECK(step(1));
        aud.policy().clientGone(210);
        sim.hold(false);
        CHECK(wait([&] { return settled() && near(aud.baseGain(), 0.5) && near(music.gain(), 0.5); }));  // the hand's, whole
        CHECK(volumeText() == "50%");
        aud.policy().clientGone(110);
        sim.removeStream(music.node);
        sim.removeStream(her.node);
        CHECK(wait([&] { return settled() && host.projection().audible.empty(); }));
    }
    std::puts("PASS M2 the volume without Nina: a hand sets it when she is away, while she speaks, and as she dies");

    // ---- AUD-EXP-P02: Radio audible while another presentation is visually
    // foreground; Home and the Nina toggle do not change playback intent.
    Client radio(aud, 100, "radio"), nav(aud, 300, "navigation"), nina(aud, 200, "nina");
    radio.ask(FocusMode::Gain, 0, 101);
    CHECK(wait([&] { return radio.state() == LeaseState::Active && l8Audible("activity:radio"); }));
    CHECK(near(radio.gain(), 0.5));
    host.select("receiver.full");  // the visual stand-in for Navigation (no navigation feature yet)
    CHECK(wait([&] { return host.active() == "receiver.full"; }));
    CHECK(wait([&] { return aud.snapshot().activity.presentation == "receiver.full"; }));  // context observed
    const size_t radioEvents = radio.events.size();
    host.home();
    CHECK(wait([&] { return host.mode() == "home"; }));
    host.minimize();
    CHECK(wait([&] { return !host.projection().appliedPersona; }));
    host.restore();
    CHECK(wait([&] { return host.projection().appliedPersona; }));
    host.select("receiver.full");
    CHECK(wait([&] { return host.active() == "receiver.full"; }));
    CHECK(radio.state() == LeaseState::Active && radio.intent() == Intent::Playing && near(radio.gain(), 0.5));
    CHECK(radio.events.size() == radioEvents && l8Audible("activity:radio"));
    CHECK(host.projection().applied == "receiver.full");  // audible is not applied, applied is not audible
    std::puts("PASS AUD-EXP-P02 Radio audible while another presentation is foreground; Home and Nina toggles change nothing");

    // ---- AUD-EXP-P03: a bounded prompt: the duck is confirmed before the prompt
    // may play, its release restores the current base gain. Correlated trace.
    const int from = aud.trace().size();
    const Response prompt = nav.ask(FocusMode::GainTransientMayDuck, 4000, 303);
    CHECK(prompt.state == LeaseState::Pending && !nav.told(Notice::Granted));
    CHECK(wait([&] { return nav.state() == LeaseState::Active && l8Audible("activity:navigation"); }));
    CHECK(near(radio.gain(), 0.125) && l8Audible("activity:radio") && host.active() == "receiver.full");
    CHECK(nav.release() == Reason::None);
    CHECK(wait([&] { return settled() && near(radio.gain(), 0.5) && !l8Audible("activity:navigation"); }));
    {
        const auto& t = aud.trace();
        const QString duck = QString("node=%1 StreamGain=0.2500").arg(radio.node);
        const int cmd = indexOf(t, duck, from);
        CHECK(cmd >= 0);
        const QString req = t[cmd].section("req=", 1).section(' ', 0, 0);
        const int ack = indexOf(t, "backend.confirmed req=" + req + " ", cmd);
        const int own = indexOf(t, QString("node=%1 StreamMute=0.0000").arg(nav.node), from);
        const int granted = indexOf(t, QString("lease=%1 stream=%2 active GAIN reason=none corr=303")
                                           .arg(prompt.lease).arg(nav.reg.stream), from);
        const int observed = indexOf(t, "audible=[radio,navigation]", granted);
        const int released = indexOf(t, QString("lease=%1 stream=%2 released").arg(prompt.lease).arg(nav.reg.stream), granted);
        // The restore is commanded while the release is evaluated: before the
        // published "released" event, after the grant and its observation.
        const int restore = indexOf(t, QString("node=%1 StreamGain=1.0000").arg(radio.node), observed);
        CHECK(ack > cmd && own > ack && granted > own && observed > granted && released > observed);
        CHECK(restore > observed && restore < released);
        if (!out.isEmpty()) {
            QFile f(out + "/aud-p03-trace.txt");
            CHECK(f.open(QIODevice::WriteOnly));
            f.write("# AUD-EXP-P03: navigation prompt over Radio, correlation 303 (simulated backend)\n");
            for (int i = from; i < t.size(); ++i) f.write((t[i] + "\n").toUtf8());
        }
    }
    std::puts("PASS AUD-EXP-P03 duck confirmed before the prompt's grant, release restores 0.5000; trace in aud-p03-trace.txt");

    // ---- AUD-EXP-P04: volume during a duck, overlap and cancellation, manual
    // pause and source change: no stale restoration.
    nav.ask(FocusMode::GainTransientMayDuck, 4000, 304);
    CHECK(wait([&] { return nav.state() == LeaseState::Active && settled(); }));
    CHECK(step(-1));  // the user's master volume, L7 -> AUD
    CHECK(wait([&] { return settled() && near(aud.baseGain(), 0.45); }));
    CHECK(volumeText() == "45%" && near(radio.gain(), 0.45 * 0.25));  // the control shows the base
    // VAL-IT04 (the volume): a level that no one has confirmed is not shown.
    // Two quick steps before any confirmation both count (AUD steps from its target).
    sim.hold(true);
    CHECK(step(-1) && step(-1));
    QTest::qWait(100);
    CHECK(volumeText() == "45%");  // still the confirmed value
    sim.hold(false);
    CHECK(wait([&] { return settled() && near(aud.baseGain(), 0.35); }));
    CHECK(step(1) && step(1));
    CHECK(wait([&] { return settled() && near(aud.baseGain(), 0.45) && volumeText() == "45%"; }));
    nav.release();
    CHECK(wait([&] { return settled() && near(radio.gain(), 0.45); }));  // the new base, not 0.5
    // Overlap: Nina speaks, navigation interrupts her (§6), then Nina cancels.
    nina.ask(FocusMode::GainTransientMayDuck, 8000, 401);
    CHECK(wait([&] { return nina.state() == LeaseState::Active && settled() && near(radio.gain(), 0.45 * 0.15); }));
    nav.ask(FocusMode::GainTransientMayDuck, 4000, 402);
    sim.setRunning(nina.node, false);  // Nina pauses for the prompt
    CHECK(wait([&] { return nav.state() == LeaseState::Active && settled(); }));
    CHECK(nina.state() == LeaseState::Suspended && near(radio.gain(), 0.45 * 0.25));  // a suspended lease ducks nothing
    CHECK(nina.release() == Reason::None);  // cancelled while suspended
    nav.release();
    CHECK(wait([&] { return settled() && near(radio.gain(), 0.45); }));
    CHECK(!nina.told(Notice::Restored) && nina.state() == LeaseState::Released);  // not brought back
    // A manual pause during an interruption is not undone by its end.
    nav.ask(FocusMode::GainTransient, 4000, 403);  // no ducking permitted: the radio is suspended
    CHECK(wait([&] { return radio.state() == LeaseState::Suspended; }));
    sim.setRunning(radio.node, false);
    CHECK(aud.policy().reportIntent(radio.id, radio.reg.stream, Intent::Paused) == Reason::None);
    CHECK(wait([&] { return nav.state() == LeaseState::Active; }));
    nav.release();
    CHECK(wait([&] { return radio.state() == LeaseState::Active && radio.told(Notice::Restored); }));
    CHECK(!radio.events.back().resume);  // restored, told not to resume
    // A source change during an interruption ends the old lease.
    aud.policy().reportIntent(radio.id, radio.reg.stream, Intent::Playing);
    sim.setRunning(radio.node, true);
    nav.ask(FocusMode::GainTransient, 4000, 404);
    CHECK(wait([&] { return radio.state() == LeaseState::Suspended; }));
    sim.setRunning(radio.node, false);
    aud.policy().reportIntent(radio.id, radio.reg.stream, Intent::SourceChanged);
    CHECK(radio.state() == LeaseState::Revoked);
    nav.release();
    CHECK(wait([&] { return settled() && !l8Audible("activity:radio") && radio.view()->muted; }));
    std::puts("PASS AUD-EXP-P04 volume during a duck restores the new base; overlap, cancellation, pause, source change: no stale restoration");

    // ---- AUD-EXP-P05: failure paths; no false active grant reaches L8.
    aud.policy().reportIntent(radio.id, radio.reg.stream, Intent::Playing);
    sim.setRunning(radio.node, true);
    radio.ask(FocusMode::Gain, 0, 501);
    CHECK(wait([&] { return radio.state() == LeaseState::Active && settled(); }));
    audibleSeen.clear();
    sim.failNext(radio.node, Property::StreamGain);  // the duck cannot be applied
    nav.ask(FocusMode::GainTransientMayDuck, 4000, 502);
    CHECK(wait([&] { return nav.state() == LeaseState::Revoked; }));
    CHECK(nav.events.back().reason == Reason::BackendFailed && !nav.told(Notice::Granted));
    CHECK(wait([&] { return settled(); }));
    CHECK(!everAudible("activity:navigation") && near(radio.gain(), 0.45));
    // Owner death: the TTS process dies mid-prompt.
    nina.ask(FocusMode::GainTransientMayDuck, 8000, 503);
    CHECK(wait([&] { return nina.state() == LeaseState::Active && settled(); }));
    aud.policy().clientGone(nina.id.pid);
    CHECK(nina.state() == LeaseState::Revoked && nina.events.back().reason == Reason::OwnerGone);
    CHECK(wait([&] { return settled() && near(radio.gain(), 0.45) && !l8Audible("activity:nina"); }));
    // Expiry, then a duplicate release.
    nav.ask(FocusMode::GainTransientMayDuck, 300, 504);
    CHECK(wait([&] { return nav.state() == LeaseState::Active; }));
    CHECK(wait([&] { return nav.state() == LeaseState::Revoked; }, 2000));
    CHECK(nav.events.back().reason == Reason::Expired);
    const size_t navEvents = nav.events.size();
    CHECK(nav.release() == Reason::None && nav.release() == Reason::None && nav.events.size() == navEvents);
    CHECK(wait([&] { return settled() && near(radio.gain(), 0.45); }));
    // Pending is not audible: a prompt that suspends the radio waits for it to
    // pause (or for the pause bound). Meanwhile its own stream stays muted, and
    // the suspended radio, though not yet silent, holds no focus: not audible to L8.
    audibleSeen.clear();
    nav.ask(FocusMode::GainTransient, 4000, 505);
    CHECK(wait([&] { return radio.state() == LeaseState::Suspended && settled(); }));
    QTest::qWait(300);
    CHECK(nav.state() == LeaseState::Pending && sim.value(nav.node, Property::StreamMute) > 0.5);
    CHECK(!everAudible("activity:navigation") && !l8Audible("activity:radio") && !radio.view()->muted);
    CHECK(wait([&] { return nav.state() == LeaseState::Active && l8Audible("activity:navigation"); }, 3000));
    nav.release();
    CHECK(wait([&] { return radio.state() == LeaseState::Active && settled() && near(radio.gain(), 0.45); }));
    // A stale service epoch is refused.
    CHECK(aud.policy().request(nav.id, nav.reg.stream, nav.reg.token, 0, FocusMode::Gain).reason == Reason::StaleEpoch);
    // A backend restart (a new backend generation): leases are suspended until
    // the snapshot is reconciled, a confirmation from the old epoch is dropped,
    // and L8 never sees a grant that is not confirmed.
    const uint64_t oldEpoch = sim.epoch();
    const auto ignored = aud.snapshot().ignored;
    sim.start();
    aud.policy().applied(oldEpoch, 1, 0.0);
    CHECK(aud.snapshot().ignored == ignored + 1);
    CHECK(wait([&] { return radio.state() == LeaseState::Active && radio.told(Notice::Restored) && settled(); }));
    CHECK(l8Audible("activity:radio") && near(radio.gain(), 0.45));
    // Reconnect: a client (or consumer) takes the snapshot, nothing is replayed.
    const size_t commands = sim.log.size();
    const Snapshot snap = aud.policy().snapshot();
    CHECK(snap.leases.size() == 1 && snap.leases[0].stream == radio.reg.stream && sim.log.size() == commands);
    std::puts("PASS AUD-EXP-P05 backend failure, owner death, expiry, duplicate release, stale epoch, backend restart: no false grant");

    // ---- AUD-EXP-P06: L8 unavailable, then replaced by a new instance.
    const size_t sent = aud.observationsSent();
    const uint64_t oldSession = host.projection().epoch;
    shell.dropExperience();
    CHECK(step(1));  // still L7 -> AUD, L8 is not on this path
    CHECK(wait([&] { return settled() && near(aud.baseGain(), 0.5) && volumeText() == "50%"; }));
    nav.ask(FocusMode::GainTransientMayDuck, 4000, 601);  // the native path keeps working
    CHECK(wait([&] { return nav.state() == LeaseState::Active && settled(); }));
    nav.release();
    CHECK(wait([&] { return settled() && near(radio.gain(), 0.5); }));
    CHECK(aud.observationsSent() == sent);  // nothing went to an absent L8
    const size_t before = sim.log.size(), radioBefore = radio.events.size();
    shell.replaceExperience();
    CHECK(host.projection().epoch != oldSession);
    CHECK(l8Audible("activity:radio") && !l8Audible("activity:navigation"));  // from the snapshot
    CHECK(aud.observationsSent() == sent + 1);
    CHECK(wait([&] { return host.mode() == "home"; }));  // L7 follows the new session to Home
    QTest::qWait(100);
    CHECK(sim.log.size() == before && radio.events.size() == radioBefore);  // nothing replayed
    CHECK(radio.state() == LeaseState::Active && near(radio.gain(), 0.5));
    // Trusted policy installs a newer binding: the old one is refused, the new one works.
    CHECK(aud.policy().installBinding({"systemui.master", 2}) == Reason::None);
    CHECK(aud.setVolume(0.3) == int(Reason::StaleBinding) && near(aud.baseGain(), 0.5));
    aud.applyBinding({"systemui.master", 2});
    CHECK(step(-1));
    CHECK(wait([&] { return settled() && near(aud.baseGain(), 0.45); }));
    std::puts("PASS AUD-EXP-P06 L8 down and replaced: Radio plays, volume works, new L8 reconciled from a snapshot; stale binding refused");

    if (!out.isEmpty()) {
        QFile f(out + "/aud-trace.txt");
        if (f.open(QIODevice::WriteOnly))
            for (const auto& line : aud.trace()) f.write((line + "\n").toUtf8());
        shell.window->grabWindow().save(out + "/aud-p06-home.png");
    }
    return 0;
}
