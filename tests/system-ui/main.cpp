// System UI scenarios UI-P01..P05 (System UI Engineering Prototype v0.1, §7) and
// the integrated L8-P02..P05 (Experience Foundation v0.1, §7), host SITL,
// offscreen: geometry against mockups A/B, the registry-driven launcher going
// through L8, Home cards and the full presentation, Nina minimize/restore, and
// the failure paths (stale selection, backend crash, QML failure, removal while
// active). Gestures are mouse clicks on the real items. Screenshots go to $OUT.
#include "Shell.h"
#include <QGuiApplication>
#include <QJsonArray>
#include <QTest>
#include <QtQml/qqmlextensionplugin.h>
#include <csignal>
#include <cerrno>
#include <cstdio>

Q_IMPORT_QML_PLUGIN(IVX_SystemUIPlugin)

#define CHECK(condition) do { if (!(condition)) { \
    qCritical() << "Failed at" << __LINE__ << #condition; return 1; \
} } while (false)

using State = ivx::Registry::State;

static bool reaped(qint64 pid) { return pid > 0 && ::kill(pid, 0) < 0 && errno == ESRCH; }

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    CHECK(argc == 12);
    const QString out = qEnvironmentVariable("OUT");
    ivx::ui::Shell shell;
    auto& core = shell.core;
    auto& host = shell.host;
    QList<ivx::experience::Decision> decisions;
    QObject::connect(&host, &ivx::ui::PresentationHost::decided,
                     [&](const ivx::experience::Decision& d) { decisions.append(d); });

    auto item = [&](const QString& name) { return shell.item(name); };
    auto rect = [&](const QString& name) {
        auto* i = item(name);
        return i && i->isVisible() ? i->mapRectToScene(QRectF(0, 0, i->width(), i->height())).toRect() : QRect();
    };
    auto click = [&](const QString& name) {
        auto* i = item(name);
        if (!i || !i->isVisible()) { qCritical() << "no visible" << name; return false; }
        QTest::mouseClick(shell.window, Qt::LeftButton, {}, i->mapToScene(QPointF(i->width() / 2, i->height() / 2)).toPoint());
        return true;
    };
    auto wait = [&](auto condition, int ms = 4000) { return QTest::qWaitFor(condition, ms); };
    auto shot = [&](const QString& name) {
        QTest::qWait(50);
        if (!out.isEmpty()) shell.window->grabWindow().save(out + "/" + name + ".png");
    };
    auto shown = [](QQuickItem* i) { return i ? i->property("shown").toString() : QString(); };
    auto projection = [&] { return host.projection(); };

    // Nina as a persona component (contract ivx.persona/1): the reference window
    // host with a fixture item, in its own process, started with L8.
    const QString manifestPath = qEnvironmentVariable("TEST_TMPDIR", "/tmp") + "/persona.json";
    {
        QFile file(manifestPath);
        CHECK(file.open(QIODevice::WriteOnly));
        file.write(QJsonDocument(QJsonObject{
            {"id", "nina"}, {"kind", "persona"}, {"contract", "ivx.persona/1"}, {"mandatory", true},
            {"version", "0-fixture"}, {"appId", "ivx-nina"},
            {"exec", QJsonArray{argv[10], "--app-id", "ivx-nina", "--qml", argv[11]}}}).toJson());
    }
    QString personaError;
    {   // Refused: a relative program, and a manifest setting anything but NINA_*.
        ivx::ui::PersonaComponent refused;
        auto write = [&](const QString& name, const QJsonObject& m) -> QString {
            const auto path = qEnvironmentVariable("TEST_TMPDIR", "/tmp") + "/" + name;
            QFile file(path);
            if (!file.open(QIODevice::WriteOnly)) return {};
            file.write(QJsonDocument(m).toJson());
            return path;
        };
        QJsonObject base{{"id", "nina"}, {"kind", "persona"}, {"contract", "ivx.persona/1"},
                         {"appId", "ivx-nina"}, {"exec", QJsonArray{argv[10]}}};
        auto relative = base;
        relative["exec"] = QJsonArray{"ivx-persona"};
        CHECK(!refused.load(write("relative.json", relative), &personaError) && personaError.contains("absolute"));
        auto preload = base;
        preload["env"] = QJsonObject{{"LD_PRELOAD", "/tmp/x.so"}};
        CHECK(!refused.load(write("preload.json", preload), &personaError) && personaError.contains("LD_PRELOAD"));
    }
    qputenv("NINA_TOKEN", "from-l8");
    qputenv("QML_IMPORT_PATH", "/not/for/her");
    CHECK(shell.usePersona(manifestPath, &personaError));
    auto& nina = shell.persona;
    auto region = [&] {  // the persona region in global coordinates, as the component must cover it
        auto* r = item("persona.region");
        return r && r->isVisible()
            ? r->mapRectToScene(QRectF(0, 0, r->width(), r->height())).toRect().translated(shell.window->position())
            : QRect();
    };

    // UI-P01: the persistent surface and the geometry fixture (mockup A).
    CHECK(shell.load());
    CHECK(QTest::qWaitForWindowExposed(shell.window));
    CHECK(shell.window->width() == 1280 && shell.window->height() == 400);
    CHECK(wait([&] { return rect("application") == QRect(0, 64, 910, 336); }));
    CHECK(rect("topBar") == QRect(0, 0, 910, 64));
    CHECK(rect("persona") == QRect(910, 0, 370, 400));
    CHECK(host.mode() == "home" && host.policy() == "L8 reference (deterministic)");
    CHECK(projection().desiredPersona && projection().appliedPersona && !projection().pending);
    shot("p01-home-empty");
    // Nina starts with L8 and covers her region under the System UI's header.
    CHECK(wait([&] { return nina.ready() && nina.shown(); }));
    CHECK(region().size() == QSize(370, 336) && region().topLeft() == shell.window->position() + QPoint(910, 64));
    CHECK(wait([&] { return nina.appliedRect() == region(); }));
    CHECK(item("persona.fallback")->property("text").toString().isEmpty());
    const auto ninaPid = nina.pid();
    {   // Her environment: NINA_* from L8's, none of the System UI's QML/library paths.
        QFile environ(QString("/proc/%1/environ").arg(nina.pid()));
        CHECK(environ.open(QIODevice::ReadOnly));
        const auto vars = environ.readAll().split('\0');
        CHECK(vars.contains("NINA_TOKEN=from-l8"));
        for (const auto& v : vars) CHECK(!v.startsWith("QML_IMPORT_PATH=") && !v.startsWith("LD_LIBRARY_PATH="));
    }
    CHECK(ninaPid > 0 && ninaPid != app.applicationPid());
    std::puts("PASS NINA-P01 the persona component starts with L8 and covers 370x336 at (910,64)");
    std::puts("PASS UI-P01 1280x400 surface, main 910 + persona 370, top bar 64; L8 starts at Home, Nina expanded");

    // UI-P02: launcher entries come from the registry; no shell edits.
    CHECK(!item("launcher.radio"));
    CHECK(shell.discover(argv[1], argv[2], argv[3]));
    CHECK(shell.discover(argv[4], argv[5], argv[6]));
    CHECK(wait([&] { return item("launcher.radio") && item("launcher.receiver"); }));
    CHECK(wait([&] { return rect("launcher.radio").x() > 0 && rect("launcher.radio").x() < rect("launcher.receiver").x(); }));
    CHECK(!shell.discover(argv[1], argv[2], argv[3]));  // duplicate identity refused
    QTest::qWait(50);
    CHECK(shell.features.count() == 2 && core.ids() == QStringList({"radio", "receiver"}));
    CHECK(shell.discover(argv[7], argv[8], argv[9]));
    CHECK(wait([&] { return item("launcher.broken"); }));
    CHECK(core.remove("broken"));
    CHECK(wait([&] { return !item("launcher.broken"); }) && shell.features.count() == 2);
    std::puts("PASS UI-P02 registry-driven launcher: two generated features, add/remove, duplicate refused");

    // UI-P03 / L8-P02: Home cards; a launcher selection goes through L8 and is
    // applied only on acknowledgement; Home again; denied targets.
    CHECK(wait([&] { return host.card("radio"); }));
    CHECK(host.card("radio")->parentItem() == item("slot.media.0") && shown(host.card("radio")) == "No signal");
    CHECK(!host.card("receiver") && core.state("receiver") == State::Registered);  // no card, not started
    CHECK(shell.inject("radio", 1, 100900000));
    CHECK(wait([&] { return shown(host.card("radio")) == "100.9 MHz"; }));
    shot("p03-home-cards");
    decisions.clear();
    CHECK(click("launcher.radio"));
    CHECK(decisions.size() == 1 && decisions[0].target == "radio.full");
    CHECK(decisions[0].status == ivx::experience::DecisionStatus::Pending);  // radio is ready: applied at once
    CHECK(wait([&] { return host.active() == "radio.full"; }));
    CHECK(!host.card("radio") && host.full()->parentItem() == item("fullSlot"));
    CHECK(shown(host.full()) == "100.9 MHz" && projection().activity == "activity:radio");
    CHECK(rect("fullSlot") == QRect(10, 64, 890, 326));
    shot("p03-full-radio");  // state C: full native app, Nina expanded
    CHECK(click("launcher.home"));
    CHECK(wait([&] { return host.mode() == "home" && host.card("radio"); }));
    CHECK(core.state("radio") == State::Active);  // Home stops nothing
    CHECK(wait([&] { return shown(host.card("radio")) == "100.9 MHz"; }));
    host.select("camera.full");
    CHECK(decisions.last().status == ivx::experience::DecisionStatus::Denied);
    CHECK(host.status() == "unknown presentation");
    CHECK(core.setEnabled("receiver", false));
    CHECK(wait([&] { return shell.features.snapshot().find("receiver")->state == "Disabled"; }));
    CHECK(click("launcher.receiver"));
    CHECK(host.status() == "receiver is disabled" && host.mode() == "home");
    CHECK(wait([&] { return item("status")->property("text").toString() == "receiver is disabled"; }));
    CHECK(core.setEnabled("receiver", true));
    std::puts("PASS UI-P03/L8-P02 Home card, full presentation applied on acknowledgement, Home, denials");

    // UI-P04 / L8-P05: minimize and restore Nina; the mic restores the panel only.
    CHECK(!item("mic")->isVisible());
    CHECK(click("persona.minimize"));
    CHECK(wait([&] { return rect("application") == QRect(0, 64, 1280, 336); }));
    CHECK(shell.layout.descriptor().application == rect("application"));
    // Acknowledged once Nina's window reports itself hidden, not before.
    CHECK(wait([&] { return !projection().appliedPersona; }) && !nina.shown());
    CHECK(shell.layout.descriptor().revision == projection().layoutRevision);
    const auto minimizedRevision = projection().layoutRevision;
    CHECK(!projection().appliedPersona && rect("persona").isNull() && rect("topBar") == QRect(0, 0, 1280, 64));
    CHECK(!nina.shown() && nina.pid() == ninaPid);  // hidden, still running
    CHECK(item("mic")->isVisible() && rect("mic").right() < 1280);
    CHECK(wait([&] { return host.card("radio") && host.card("radio")->width() > 300; }));
    shot("p04-home-minimized");  // mockup B
    CHECK(click("launcher.radio"));  // independent of the presentation
    CHECK(wait([&] { return host.active() == "radio.full"; }) && !projection().appliedPersona);
    CHECK(wait([&] { return rect("fullSlot") == QRect(10, 64, 1260, 326); }));
    CHECK(click("mic"));
    CHECK(wait([&] { return rect("persona") == QRect(910, 0, 370, 400); }));
    CHECK(wait([&] { return rect("application") == QRect(0, 64, 910, 336); }));
    CHECK(shell.layout.descriptor().persona == rect("persona"));
    CHECK(wait([&] { return projection().appliedPersona; }));  // once Nina's window shows again
    CHECK(projection().layoutRevision > minimizedRevision);
    CHECK(!shell.layout.captureGranted() && !item("mic")->isVisible());
    CHECK(host.active() == "radio.full" && projection().appliedPersona);
    CHECK(wait([&] { return nina.shown() && nina.appliedRect() == region(); }) && nina.pid() == ninaPid);
    std::puts("PASS UI-P04/L8-P05 Nina minimize/restore independent of the presentation, no capture grant");

    // Nina's process crashes: the System UI says so in her region, restarts her,
    // and places her again; the presentation is untouched.
    CHECK(::kill(ninaPid, SIGKILL) == 0);
    CHECK(wait([&] { return nina.state() == "restarting"; }));
    CHECK(item("persona.fallback")->property("text").toString() == "Nina is restarting…");
    CHECK(host.active() == "radio.full");
    CHECK(wait([&] { return nina.ready() && nina.shown() && nina.appliedRect() == region(); }));
    CHECK(nina.pid() != ninaPid && nina.restarts() == 1 && reaped(ninaPid));
    // Minimized while she is down: the layout is acknowledged alone; she comes back hidden.
    const auto secondPid = nina.pid();
    CHECK(::kill(secondPid, SIGKILL) == 0);
    CHECK(wait([&] { return nina.state() == "restarting"; }));
    CHECK(click("persona.minimize"));
    CHECK(wait([&] { return !projection().appliedPersona; }));
    CHECK(wait([&] { return nina.ready() && nina.appliedRevision() > 0 && !nina.shown(); }));
    CHECK(click("mic"));
    CHECK(wait([&] { return projection().appliedPersona && nina.shown() && nina.appliedRect() == region(); }));
    std::puts("PASS NINA-P02 crash: truthful fallback, restart, placed again; minimize while down");

    // UI-P05 / L8-P03: delayed readiness and stale selections.
    CHECK(click("launcher.receiver"));
    CHECK(host.pending() == "receiver.full" && host.active() == "radio.full");  // decided, not applied
    CHECK(core.state("receiver") == State::Starting);
    CHECK(click("launcher.home"));  // before the receiver backend is ready
    CHECK(wait([&] { return host.mode() == "home" && !projection().pending; }));
    CHECK(wait([&] { return core.state("receiver") == State::Ready; }));  // started; never attached
    CHECK(!host.full() && host.active().isEmpty());
    CHECK(click("launcher.receiver"));
    CHECK(click("launcher.radio"));  // supersedes the receiver selection
    CHECK(wait([&] { return host.active() == "radio.full"; }));
    QTest::qWait(100);
    CHECK(host.active() == "radio.full" && !projection().pending);
    std::puts("PASS UI-P05/L8-P03 pending vs applied; Home and a newer selection fence a pending one");

    // L8-P04: backend failure while shown: L8 selects Home; the other feature is unharmed.
    CHECK(click("launcher.receiver"));
    CHECK(wait([&] { return host.active() == "receiver.full"; }));
    CHECK(wait([&] { return host.card("radio"); }));  // radio left full: its card returns
    bool invalidatedBeforeHome = false;
    const auto invalidation = QObject::connect(&host, &ivx::ui::PresentationHost::changed, &app, [&] {
        const auto p = projection();
        if (!p.appliedValid && p.pending && p.desired.empty()) {
            invalidatedBeforeHome = host.mode() == "unavailable" && host.active().isEmpty() &&
                                    p.applied == "receiver.full" && !item("home")->isVisible();
        }
    });
    const auto pid = core.backendPid("receiver");
    CHECK(pid > 0 && ::kill(pid, SIGKILL) == 0);
    CHECK(wait([&] { return host.mode() == "home" && !projection().pending; }));
    QObject::disconnect(invalidation);
    CHECK(invalidatedBeforeHome && item("home")->isVisible());
    CHECK(host.status() == "receiver: Backend crashed" && reaped(pid));
    CHECK(core.state("radio") == State::Active && host.card("radio"));
    CHECK(click("launcher.receiver"));  // failed targets are denied
    CHECK(host.status() == "receiver has failed: Backend crashed" && host.mode() == "home");
    shot("p05-backend-crash");
    // QML failure after readiness: the pending selection is fenced; Home stays.
    CHECK(shell.discover(argv[7], argv[8], argv[9]));
    CHECK(wait([&] { return item("launcher.broken"); }));
    CHECK(click("launcher.broken"));
    CHECK(wait([&] { return !projection().pending && host.status().startsWith("broken: "); }));
    CHECK(host.mode() == "home");
    // Removal while active: Core disables it, L8 selects Home, the entry goes.
    CHECK(core.setEnabled("receiver", false) && core.setEnabled("receiver", true));  // operator recovery
    CHECK(wait([&] { return shell.features.snapshot().find("receiver")->state == "Registered"; }));
    CHECK(click("launcher.receiver"));
    CHECK(wait([&] { return host.active() == "receiver.full"; }));
    CHECK(core.setEnabled("receiver", false));
    CHECK(wait([&] { return host.mode() == "home" && !projection().pending; }));
    CHECK(wait([&] { return core.state("receiver") == State::Disabled; }) && core.remove("receiver"));
    CHECK(wait([&] { return !item("launcher.receiver"); }));
    CHECK(host.card("radio") && projection().activities == std::vector<std::string>{"activity:radio"});
    std::puts("PASS L8-P04 backend crash, QML failure and removal while active reconcile to Home");

    // Reject a requested switch that did not actually become visible. The
    // confirmed Home surface and Radio card must both survive rollback.
    auto* slot = item("fullSlot");
    const auto hidden = QObject::connect(slot, &QQuickItem::visibleChanged, &app, [slot] {
        if (slot->isVisible()) slot->setVisible(false);
    }, Qt::DirectConnection);
    host.select("radio.full");
    CHECK(wait([&] { return !projection().pending && host.card("radio"); }));
    QObject::disconnect(hidden);
    CHECK(host.mode() == "home" && !host.full() && item("home")->isVisible());
    CHECK(host.status() == "presentation or layout did not match");
    std::puts("PASS L8 confirms Home only after execution and rejects an invisible full panel");

    // Replacing a card destroys it inside Core::present. A direct callback
    // selects another feature while the first decision is still on the stack.
    CHECK(shell.discover(argv[4], argv[5], argv[6]));
    CHECK(wait([&] { return item("launcher.receiver"); }));
    bool replaced = false;
    bool staleApplied = false;
    const auto monitor = QObject::connect(&host, &ivx::ui::PresentationHost::changed, &app, [&] {
        if (host.active() == "radio.full") staleApplied = true;
    });
    QObject::connect(host.card("radio"), &QObject::destroyed, &app, [&] {
        replaced = true;
        host.select("receiver.full");
        QCoreApplication::processEvents();
    }, Qt::DirectConnection);
    host.select("radio.full");
    CHECK(wait([&] { return host.active() == "receiver.full" && !projection().pending; }));
    CHECK(replaced && !staleApplied && host.card("radio"));
    CHECK(host.full() && host.full()->parentItem() == slot && host.full()->isVisible());
    CHECK(slot->childItems().size() == 1);

    // Invalidate from the same destruction point. The stale candidate must
    // never replace the confirmed Receiver or revive the stopping feature.
    QPointer<QQuickItem> confirmed = host.full();
    bool disabled = false;
    QObject::connect(host.card("radio"), &QObject::destroyed, &app, [&] {
        disabled = core.setEnabled("radio", false);
    }, Qt::DirectConnection);
    host.select("radio.full");
    CHECK(wait([&] { return core.state("radio") == State::Disabled && !projection().pending; }));
    CHECK(disabled && !staleApplied && confirmed && host.full() == confirmed && confirmed->isVisible());
    CHECK(host.active() == "receiver.full" && slot->childItems().size() == 1);
    QObject::disconnect(monitor);
    CHECK(core.setEnabled("radio", true));
    host.home();
    CHECK(wait([&] { return host.mode() == "home" && host.card("radio"); }));
    CHECK(core.setEnabled("receiver", false));
    CHECK(wait([&] { return core.state("receiver") == State::Disabled; }) && core.remove("receiver"));
    std::puts("PASS reentrant selection and disable during Core::present reconcile stale candidates");

    // A non-fixture height distinguishes the real layout from requested
    // constants. Only the Qt scene is measured here, without a compositor.
    shell.window->resize(1280, 440);
    CHECK(wait([&] { return rect("application").height() == 376; }));
    host.minimize();
    CHECK(wait([&] { return !projection().appliedPersona; }));
    const auto observed = shell.layout.descriptor();
    CHECK(observed.application == rect("application") && observed.application.height() == 376);
    CHECK(observed.window == QRect(0, 0, 1280, 440) && observed.revision == projection().layoutRevision);
    CHECK(observed.application != shell.layout.application());
    std::puts("PASS layout acknowledgement uses measured Qt geometry after host resize");

    CHECK(core.remove("broken"));
    const auto radioPid = core.backendPid("radio");
    CHECK(core.deactivate("radio"));
    CHECK(wait([&] { return core.state("radio") == State::Registered && reaped(radioPid); }));
    return 0;
}
