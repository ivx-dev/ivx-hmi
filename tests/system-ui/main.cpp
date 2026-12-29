// System UI scenarios UI-P01..P05 (System UI Engineering Prototype v0.1, §7) and
// the integrated L8-P02..P05 (Experience Foundation v0.1, §7), host SITL,
// offscreen: geometry against mockups A/B, the registry-driven launcher going
// through L8, Home cards and the full presentation, Nina minimize/restore, and
// the failure paths (stale selection, backend crash, QML failure, removal while
// active). Gestures are mouse clicks on the real items. Screenshots go to $OUT.
#include "HomeColumn.h"
#include "Shell.h"
#include "PluginNodes.h"
#include <QGuiApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QLocalSocket>
#include <QSet>
#include <QTemporaryDir>
#include <QTest>
#include <QtQml/qqmlextensionplugin.h>
#include <algorithm>
#include <csignal>
#include <cerrno>
#include <cstdio>
#include <memory>
#include <pwd.h>
#include <unistd.h>

Q_IMPORT_QML_PLUGIN(IVX_SystemUIPlugin)

#define CHECK(condition) do { if (!(condition)) { \
    qCritical() << "Failed at" << __LINE__ << #condition; return 1; \
} } while (false)

using State = ivx::Registry::State;

static bool reaped(qint64 pid) { return pid > 0 && ::kill(pid, 0) < 0 && errno == ESRCH; }

static QList<QByteArray> environment(qint64 pid) {
    QFile file(QString("/proc/%1/environ").arg(pid));
    return pid > 0 && file.open(QIODevice::ReadOnly) ? file.readAll().split('\0') : QList<QByteArray>{};
}

static bool hasPrefix(const QList<QByteArray>& vars, const QByteArray& prefix) {
    for (const auto& v : vars) if (v.startsWith(prefix)) return true;
    return false;
}

// In place of the on-screen keyboard: what the shell says to it, and what it says.
class Keys : public QObject {
    Q_OBJECT
    Q_PROPERTY(QSizeF room MEMBER room)
    Q_PROPERTY(bool allowed MEMBER allowed)
    Q_PROPERTY(bool voiceAllowed MEMBER voiceAllowed)
    Q_PROPERTY(bool secret MEMBER secret)
    Q_PROPERTY(bool voiceOn MEMBER voiceOn WRITE setVoiceOn)
    Q_PROPERTY(QString notice MEMBER notice)

public:
    void setVoiceOn(bool on) { if (std::exchange(voiceOn, on) != on) emit voiceRequested(on); }
    Q_INVOKABLE void voiceText(const QString& text, bool final) { said << (final ? "=" : "~") + text; }
    QSizeF room;
    bool allowed = true, voiceAllowed = true, secret = false, voiceOn = false;
    QStringList said;
    QString notice;

signals:
    void voiceRequested(bool on);
    void voiceEnabledChanged();
};

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    Keys keys;
    app.setProperty("openVirtualKeyboard", QVariant::fromValue<QObject*>(&keys));
    CHECK(argc == 13);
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
    {   // The mandatory manifest is checked field by field; a refusal is a state.
        ivx::ui::PersonaComponent refused;
        auto write = [&](const QString& name, const QJsonObject& m) -> QString {
            const auto path = qEnvironmentVariable("TEST_TMPDIR", "/tmp") + "/" + name;
            QFile file(path);
            if (!file.open(QIODevice::WriteOnly)) return {};
            file.write(QJsonDocument(m).toJson());
            return path;
        };
        const QJsonObject base{{"id", "nina"}, {"kind", "persona"}, {"contract", "ivx.persona/1"},
                               {"mandatory", true}, {"version", "0-fixture"}, {"appId", "ivx-nina"},
                               {"exec", QJsonArray{argv[10]}}};
        CHECK(refused.load(write("base.json", base), &personaError) && refused.state() == "none");
        auto bad = [&](const QString& name, auto edit, const QString& expect) {
            auto m = base;
            edit(m);
            const bool ok = !refused.load(write(name, m), &personaError) && personaError.contains(expect) &&
                            refused.state() == "invalid" && refused.error() == personaError;
            if (!ok) qCritical() << name << "->" << personaError;
            return ok;
        };
        CHECK(bad("relative.json", [](QJsonObject& m) { m["exec"] = QJsonArray{"ivx-persona"}; }, "absolute"));
        CHECK(bad("preload.json", [](QJsonObject& m) { m["env"] = QJsonObject{{"LD_PRELOAD", "/tmp/x.so"}}; }, "LD_PRELOAD"));
        CHECK(bad("noversion.json", [](QJsonObject& m) { m.remove("version"); }, "version"));
        CHECK(bad("emptyversion.json", [](QJsonObject& m) { m["version"] = " "; }, "version"));
        CHECK(bad("optional.json", [](QJsonObject& m) { m["mandatory"] = false; }, "mandatory"));
        CHECK(bad("nomandatory.json", [](QJsonObject& m) { m.remove("mandatory"); }, "mandatory"));
        CHECK(bad("execnumber.json", [&](QJsonObject& m) { m["exec"] = QJsonArray{argv[10], 7}; }, "exec entry"));
        CHECK(bad("execstring.json", [&](QJsonObject& m) { m["exec"] = argv[10]; }, "exec must be"));
        CHECK(bad("envarray.json", [](QJsonObject& m) { m["env"] = QJsonArray{"NINA_X=1"}; }, "env must be an object"));
        CHECK(bad("envnumber.json", [](QJsonObject& m) { m["env"] = QJsonObject{{"NINA_X", 1}}; }, "NINA_X"));
        CHECK(bad("unknown.json", [](QJsonObject& m) { m["preload"] = "x"; }, "unknown manifest key"));
    }
    qputenv("NINA_TOKEN", "from-l8");
    qputenv("QML_IMPORT_PATH", "/not/for/her");
    qputenv("QT_PLUGIN_PATH", "/not/for/her");
    qputenv("IVX_POINTER", "1");
    CHECK(shell.usePersona(manifestPath, &personaError));
    CHECK(qEnvironmentVariable("NINA_TOKEN").isEmpty());  // it left the System UI's environment
    qputenv("NINA_LATE", "set-after-load");  // only Core's backend filter keeps this one in
    auto& nina = shell.persona;
    auto swap = [&] {  // her orb brings her back; small she is made by her own button, "ask small"
        if (item("orb")->isVisible()) return click("orb");
        host.minimize();
        return true;
    };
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
    CHECK(wait([&] { return rect("application") == QRect(0, 62, 960, 338); }));
    CHECK(rect("topBar") == QRect(0, 0, 960, 62));
    CHECK(rect("persona") == QRect(960, 0, 320, 400));
    // Nina's part is a quarter of the screen, computed from it.
    static_assert(ivx::ui::ninasWidth(1280) == 320 && ivx::ui::ninasWidth(1920) == 480);
    CHECK(shell.layout.personaWidth() * 4 == shell.window->width());
    CHECK(host.mode() == "home" && host.policy() == "L8 reference (deterministic)");
    CHECK(projection().desiredPersona && projection().appliedPersona && !projection().pending);
    shot("p01-home-empty");
    // Nina starts with L8 and covers her region under the System UI's header.
    CHECK(wait([&] { return nina.ready() && nina.shown(); }));
    CHECK(region().size() == QSize(320, 400) && region().topLeft() == shell.window->position() + QPoint(960, 0));
    CHECK(wait([&] { return nina.appliedRect() == region(); }));
    CHECK(item("persona.fallback")->property("text").toString().isEmpty());
    const auto ninaPid = nina.pid();
    {   // Her environment: NINA_* from L8's, none of the System UI's QML/library paths.
        const auto vars = environment(nina.pid());
        CHECK(vars.contains("NINA_TOKEN=from-l8"));
        CHECK(vars.contains("IVX_POINTER=1"));  // the arrow is over both windows or over neither
        CHECK(!hasPrefix(vars, "QML_IMPORT_PATH=") && !hasPrefix(vars, "QT_PLUGIN_PATH="));
    }
    {   // Her Qt and its indirect dependencies come from her own pinned runtime (her
        // launcher's library path), never from the host's /lib.
        QStringList pinned;
        for (const auto& dir : qEnvironmentVariable("LD_LIBRARY_PATH").split(':', Qt::SkipEmptyParts))
            pinned << QFileInfo(dir).canonicalFilePath() + "/";
        QFile maps(QString("/proc/%1/maps").arg(nina.pid()));
        CHECK(maps.open(QIODevice::ReadOnly));
        QSet<QString> checked;
        for (const auto& line : maps.readAll().split('\n')) {
            const auto at = line.indexOf('/');
            if (at < 0) continue;
            const auto path = QString::fromLocal8Bit(line.mid(at));
            const auto file = QFileInfo(path).fileName();
            if (!file.startsWith("libEGL.so") && !file.startsWith("libGLdispatch.so") && !file.startsWith("libQt6Gui.so"))
                continue;
            if (std::none_of(pinned.begin(), pinned.end(), [&](const QString& dir) { return path.startsWith(dir); })) {
                qCritical() << "unpinned library" << path;
                return 1;
            }
            checked << file.section('.', 0, 0);
        }
        CHECK(checked.contains("libEGL") && checked.contains("libQt6Gui"));
    }
    CHECK(ninaPid > 0 && ninaPid != app.applicationPid());
    std::puts("PASS NINA-P01 the persona component starts with L8 and covers 370x400 at (960,0)");
    std::puts("PASS UI-P01 1280x400 surface, main 960 + persona 320, top bar 62; L8 starts at Home, Nina expanded");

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
    CHECK(host.card("radio")->parentItem() == item("home.cards") && shown(host.card("radio")) == "No signal");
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
    CHECK(!environment(core.backendPid("radio")).isEmpty());
    CHECK(!hasPrefix(environment(core.backendPid("radio")), "NINA_"));  // her credential is hers alone
    CHECK(rect("fullSlot") == QRect(10, 62, 940, 323));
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
    CHECK(core.setEnabled("receiver", true));
    std::puts("PASS UI-P03/L8-P02 Home card, full presentation applied on acknowledgement, Home, denials");

    // UI-P04 / L8-P05: minimize and restore Nina; the mic restores the panel only.
    // Nina Live's tabs and nothing else in their row but the time; her orb only while she is small.
    for (const char* gone : {"mic", "volume", "volume.mute", "status", "audio.backend"}) CHECK(!item(gone));
    CHECK(!item("orb")->isVisible() && rect("clock").right() < 960 && rect("clock").x() > rect("launcher.settings").right());
    CHECK(rect("launcher.home").right() < rect("launchers").x() + 1);
    CHECK(rect("launcher.home").y() == rect("launcher.settings").y());
    for (const char* plugin : {"launcher.receiver", "launcher.radio"}) CHECK(rect("launcher.settings").x() > rect(plugin).right());
    CHECK(click("launcher.settings") && wait([&] { return host.mode() == "settings" && item("launcher.settings")->property("current").toBool(); }));
    CHECK(!item("launcher.home")->property("current").toBool() && click("launcher.home"));
    CHECK(wait([&] { return host.mode() == "home" && !projection().pending && host.card("radio"); }));
    CHECK(rect("launcher.home").height() == 43 || rect("launcher.home").height() == 42);
    // Home is a column: a card is as wide as the page and as high as it says, and the page scrolls.
    CHECK(rect("home") == QRect(10, 62, 940, 323));
    auto* radioCard = host.card("radio");
    CHECK(radioCard->position() == QPointF() && radioCard->width() == 940 && radioCard->height() == 158);
    radioCard->setImplicitHeight(700);
    CHECK(wait([&] { return radioCard->height() == 700 && item("home.bar")->isVisible(); }));
    CHECK(item("home.page")->property("contentHeight").toReal() == 700);
    radioCard->setImplicitHeight(20);  // never lower than Live's 64
    CHECK(wait([&] { return radioCard->height() == 80 && !item("home.bar")->isVisible(); }));
    // One that has nothing to say (Frame.qml) is not there, and has no place; it is back when it has.
    radioCard->setProperty("nothing", true);
    radioCard->setImplicitHeight(90);
    CHECK(wait([&] { return !radioCard->isVisible() && item("home.page")->property("contentHeight").toReal() == 0; }));
    radioCard->setProperty("nothing", false);
    radioCard->setImplicitHeight(20);
    CHECK(wait([&] { return radioCard->isVisible() && radioCard->height() == 80; }));
    using ivx::ui::homeColumn;
    {  // the owner's rows, whatever order the plugins came in
        QStringList all{"narration", "phone", "diagnostics", "car-manual", "feeds", "videos", "cabin-management", "agenda", "web-radio", "navigation", "hvac", "weather"};
        std::stable_sort(all.begin(), all.end(), [](const auto& x, const auto& y) { return ivx::ui::homePlace(x) < ivx::ui::homePlace(y); });
        CHECK(all == QStringList({"weather", "hvac", "cabin-management", "web-radio", "videos", "agenda", "feeds", "navigation", "car-manual", "diagnostics", "phone", "narration"}));
    }
    CHECK(homeColumn({{100}, {60, true}, {90, true}, {70, true}, {50}}, 940, 10) ==
          QList<QRectF>({{0, 0, 940, 100}, {0, 110, 465, 90}, {475, 110, 465, 90}, {0, 210, 940, 70}, {0, 290, 940, 50}}));
    // More buttons than fit (a long title stands for them): the one in front is moved into sight, and
    // Home stays where it is.
    CHECK(!item("policy") && item("launcher.radio")->property("icon").toString() == "radio");
    const auto homeAt = rect("launcher.home");
    item("launcher.settings")->setProperty("text", QString(30, 'm'));
    CHECK(wait([&] { return !rect("launchers").contains(rect("launcher.settings")); }));
    CHECK(item("launchers.right")->isVisible() && !item("launchers.left")->isVisible());
    CHECK((host.settings("", "test"), wait([&] { return host.mode() == "settings"; })));
    CHECK(wait([&] { return rect("launchers").contains(rect("launcher.settings")) && item("launchers.left")->isVisible(); }));
    CHECK(rect("launcher.home") == homeAt);
    CHECK((host.home("test"), wait([&] { return host.mode() == "home"; })));
    CHECK(item("launchers")->property("contentX").toReal() == 0);
    item("launcher.settings")->setProperty("text", "Settings");
    CHECK(swap());
    CHECK(wait([&] { return rect("application") == QRect(0, 62, 1280, 338); }));
    CHECK(shell.layout.descriptor().application == rect("application"));
    // Acknowledged once Nina's window reports itself hidden, not before.
    CHECK(wait([&] { return !projection().appliedPersona; }) && !nina.shown());
    CHECK(shell.layout.descriptor().revision == projection().layoutRevision);
    const auto minimizedRevision = projection().layoutRevision;
    CHECK(!projection().appliedPersona && rect("persona").isNull() && rect("topBar") == QRect(0, 0, 1280, 62));
    CHECK(!nina.shown() && nina.pid() == ninaPid);  // hidden, still running
    CHECK(item("orb")->isVisible() && rect("orb").right() < rect("clock").x() && rect("clock").right() < 1280);
    CHECK(wait([&] { return host.card("radio") && host.card("radio")->width() == 1260; }));
    shot("p04-home-minimized");  // mockup B
    {   // Day and night (ivx-docs IVX-HMI-DAY v0.1 §2, §6): one mode, made of the person's setting and the car's DayNightMode, for the
        // Theme's palettes, the catalog's Look in each plugin's engine and its model (a page's ivx.mode).
        auto& look = shell.appearance;
        auto* theme = shell.engine.singletonInstance<QObject*>("IVX.SystemUI", "Theme");
        CHECK(theme);
        theme->setProperty("reducedMotion", true);  // at once; the fade is looked at last
        const auto* night = theme->property("night").value<QObject*>();
        const auto* day = theme->property("day").value<QObject*>();
        CHECK(night && day);
        QList<QByteArray> roles;  // every role is in both palettes, and is the Theme's
        for (int i = night->metaObject()->propertyOffset(); i < night->metaObject()->propertyCount(); ++i) roles << night->metaObject()->property(i).name();
        CHECK(roles.size() >= 16 && roles.contains("background") && roles.contains("accentText") && roles.contains("green"));
        const auto all = [&](const QObject* palette) {
            for (const auto& role : roles) {
                const auto want = palette->property(role).value<QColor>();
                if (!want.isValid() || theme->property(role).value<QColor>() != want) return qCritical() << "role" << role, false;
            }
            return true;
        };
        for (const auto& role : roles) CHECK(day->property(role).value<QColor>().isValid() && night->property(role).value<QColor>().isValid());
        CHECK(host.card("radio") && host.card("radio")->property("model").value<QObject*>());
        const auto told = [&] {  // what IVI Core carries: the radio's model, and the catalog's Look in its engine
            auto* shown = host.mode() == "full" ? host.full() : host.card("radio");
            auto* model = shown ? shown->property("model").value<QObject*>() : nullptr;
            auto* catalog = shown && qmlEngine(shown) ? qmlEngine(shown)->singletonInstance<QObject*>("IVX.Catalog", "Look") : nullptr;
            return model && catalog ? model->property("mode").toString() + " " + catalog->property("mode").toString() : QString("none");
        };
        const auto shows = [&](const char* mode) {
            const bool so = wait([&] { return shell.window->color() == QColor(mode == QByteArray("day") ? "#fdf6e3" : "#002b36") && told() == QString("%1 %1").arg(mode); });
            if (!so) qCritical() << shell.window->color() << told();
            return so && all(mode == QByteArray("day") ? day : night);
        };
        CHECK(look.choice() == "auto" && look.daylight().isEmpty() && look.mode() == "night" && shows("night"));  // before DayNightMode is heard
        CHECK(!look.choose("bright") && !look.sense("DUSK") && look.choice() == "auto" && look.daylight().isEmpty());
        CHECK(look.sense("DAY") && look.mode() == "day" && shows("day"));  // Auto follows it
        shot("day-home");
        CHECK(look.choose("dark") && look.mode() == "night" && shell.window->color() == QColor("#002b36"));  // at once: reduced motion
        CHECK(shows("night"));
        CHECK(look.sense("NIGHT") && look.sense("DAY") && look.mode() == "night" && shows("night"));  // Dark holds against it
        CHECK(look.choose("light") && look.mode() == "day" && shows("day"));
        CHECK(look.sense("NIGHT") && look.mode() == "day" && shows("day"));  // so does Light
        shot("day-home-light-at-night");
        CHECK(look.choose("auto") && look.mode() == "night" && shows("night"));  // Auto again: it is night
        shot("night-home");
        CHECK(click("launcher.radio") && wait([&] { return host.active() == "radio.full"; }));
        CHECK(look.sense("DAY") && shows("day"));
        shot("day-full-radio");
        CHECK(look.sense("NIGHT") && shows("night"));
        shot("night-full-radio");
        CHECK(click("launcher.home") && wait([&] { return host.mode() == "home" && host.card("radio"); }));
        // The change fades in 0.6 s, at once with reduced motion.
        theme->setProperty("reducedMotion", false);
        CHECK(look.sense("DAY"));
        QTest::qWait(250);
        const auto between = shell.window->color();
        CHECK(between != QColor("#002b36") && between != QColor("#fdf6e3"));
        CHECK(shows("day"));
        CHECK(look.sense("NIGHT") && shows("night"));
        std::puts("PASS UI-DAY the System UI follows DayNightMode under Auto, Light and Dark hold against it; every role in both palettes; IVI Core carries the mode to the catalog and the model; a change fades");
    }
    CHECK(click("launcher.radio"));  // independent of the presentation
    CHECK(wait([&] { return host.active() == "radio.full"; }) && !projection().appliedPersona);
    CHECK(wait([&] { return rect("fullSlot") == QRect(10, 62, 1260, 323); }));
    CHECK(swap());
    CHECK(wait([&] { return rect("persona") == QRect(960, 0, 320, 400); }));
    CHECK(wait([&] { return rect("application") == QRect(0, 62, 960, 338); }));
    CHECK(shell.layout.descriptor().persona == rect("persona"));
    CHECK(wait([&] { return projection().appliedPersona; }));  // once Nina's window shows again
    CHECK(projection().layoutRevision > minimizedRevision);
    CHECK(!shell.layout.captureGranted() && !item("orb")->isVisible());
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
    CHECK(swap());
    CHECK(wait([&] { return !projection().appliedPersona; }));
    // Only the new process's own answer to its latest (hidden) placement counts.
    CHECK(wait([&] {
        return nina.ready() && nina.pid() != secondPid &&
               nina.placement() == ivx::ui::PersonaComponent::Placement::Applied && !nina.shown();
    }));
    CHECK(swap());
    CHECK(wait([&] { return projection().appliedPersona && nina.shown() && nina.appliedRect() == region(); }));
    std::puts("PASS NINA-P02 crash: truthful fallback, restart, placed again; minimize while down");

    // UI-P05 / L8-P03: delayed readiness and stale selections.
    CHECK(shell.appearance.choose("light"));  // the receiver begins by day: its model and its Look are so from the first (L8-P04)
    CHECK(click("launcher.receiver"));
    CHECK(host.pending() == "receiver.full" && host.active() == "radio.full");  // decided, not applied
    CHECK(core.state("receiver") == State::Starting);
    CHECK(click("launcher.home"));  // before the receiver backend is ready
    CHECK(wait([&] { return host.mode() == "home" && !projection().pending; }));
    CHECK(wait([&] { return core.state("receiver") == State::Ready; }));  // started; never attached
    CHECK(!environment(core.backendPid("receiver")).isEmpty());
    CHECK(!hasPrefix(environment(core.backendPid("receiver")), "NINA_"));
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
    {   // begun by day (UI-P05)
        auto* full = host.full();
        auto* model = full ? full->property("model").value<QObject*>() : nullptr;
        auto* look = full && qmlEngine(full) ? qmlEngine(full)->singletonInstance<QObject*>("IVX.Catalog", "Look") : nullptr;
        CHECK(model && look && model->property("mode") == "day" && look->property("mode") == "day");
        CHECK(shell.appearance.choose("auto") && model->property("mode") == "night" && look->property("mode") == "night");
    }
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

    // The open cards, with a clock of the test's: a touch on the card that is up is its use, one beside it is not.
    {
        uint64_t now = 1000;
        ivx::experience::Reference timed([&] { return now; });
        host.rebind(timed);
        CHECK(wait([&] { return host.mode() == "home" && !projection().pending && host.card("radio"); }));
        const auto open = [&] {
            host.select("radio.full");
            return wait([&] { return host.active() == "radio.full"; });
        };
        const auto home = [&] { return wait([&] { return host.mode() == "home" && !projection().pending; }, 1500); };
        const auto touch = [&](const QString& name) {
            QTest::mouseClick(shell.window, Qt::LeftButton, {}, rect(name).bottomRight() - QPoint(3, 3));
        };
        CHECK(open());
        CHECK(host.stack().size() == 1 && host.stack()[0].toMap()["feature"] == "radio" && host.stack()[0].toMap()["up"].toBool());
        now += ivx::experience::PersonsCardMs - 1;
        touch("fullSlot");
        now += ivx::experience::PersonsCardMs - 1;
        CHECK(!home() && host.active() == "radio.full");
        touch("persona.region");
        now += 1;
        CHECK(home());
        CHECK(host.stack().size() == 1 && !host.stack()[0].toMap()["up"].toBool());
        host.next();
        CHECK(wait([&] { return host.active() == "radio.full"; }));
        host.settings();
        CHECK(wait([&] { return host.mode() == "settings" && !projection().pending; }) && item("settings")->isVisible());
        host.close();  // out of settings: what was there before
        CHECK(wait([&] { return host.active() == "radio.full"; }) && host.stack().size() == 1);
        host.close();
        CHECK(home() && host.stack().isEmpty() && core.state("radio") == State::Active);
        // Whether the car stands reaches Experience, also one that comes later.
        struct Nodes final : ivx::PluginNodes {
            void restart(uint32_t) override {}
            QString problem(const ivx::PluginManifest&) const override { return "none here"; }
            void know(const ivx::PluginManifest&) override {}
            bool serve(QString*) override { return true; }
            std::unique_ptr<View> load(const ivx::PluginManifest&, ivx::ViewLink*, QString*) override { return nullptr; }
            void hear(ivx::Hearing wanted) override { heard << int(wanted); }
            QList<int> heard;
        };
        auto made = std::make_unique<Nodes>();
        auto* nodes = made.get();
        core.useNodes(std::move(made));
        CHECK(!host.textAllowed());
        nodes->car(ivx::CarState::Parked);
        CHECK(wait([&] { return host.textAllowed(); }));
        const auto typing = [&] {  // as the panels have it, through Core
            auto* card = host.card("radio");
            auto* model = card ? card->property("model").value<QObject*>() : nullptr;
            return model && model->property("typing").toBool();
        };
        CHECK(typing());
        {   // The on-screen keyboard: parked only, beside Nina's panel; its voice key is her core's hearing.
            constexpr auto Off = ivx::Hearing::Off, On = ivx::Hearing::On, None = ivx::Hearing::None;
            CHECK(keys.allowed && keys.voiceAllowed && keys.room == QSizeF(960, 200));
            const auto asked = [&](ivx::Hearing last) { return !nodes->heard.isEmpty() && nodes->heard.takeLast() == int(last); };
            keys.setVoiceOn(true);
            CHECK(asked(On));
            nodes->dictated("Buy milk", false);
            nodes->dictated("Buy milk.", true);
            nodes->dictated("And bread.", true);
            CHECK(wait([&] { return keys.said.size() == 3; }) && keys.said == QStringList({"~Buy milk", "=Buy milk.", "= And bread."}));
            nodes->dictation(false, {});  // she says that nobody hears any more
            CHECK(wait([&] { return !keys.voiceOn; }) && asked(Off) && keys.notice.isEmpty());
            int turned = 0;  // the key switched on says that the person turned to her: that alone
            const auto told = QObject::connect(shell.keyboard.get(), &ivx::ui::Keyboard::turnedToHer, [&] { ++turned; });
            keys.setVoiceOn(true);  // and here she refuses, and the person reads why
            CHECK(turned == 1);
            nodes->dictation(false, "the microphone is off");
            CHECK(wait([&] { return !keys.voiceOn && keys.notice == "the microphone is off"; }) && asked(Off));
            keys.secret = true;
            emit keys.voiceEnabledChanged();
            CHECK(asked(None));
            keys.secret = false;
            emit keys.voiceEnabledChanged();
            CHECK(asked(Off));
            CHECK(turned == 1 && QObject::disconnect(told));
            host.minimize();
            CHECK(wait([&] { return keys.room == QSizeF(1280, 200); }));
            host.restore();
            CHECK(wait([&] { return keys.room == QSizeF(960, 200) && !projection().pendingPersona; }));
            // It lifts the page for a field; what the shell measures, and her window, stay where they are.
            const auto place = shell.persona.region();
            shell.window->contentItem()->setY(-120);
            const auto lifted = shell.layout.measure();
            CHECK(!place.isEmpty() && shell.persona.region() == place && lifted.application.y() == shell.layout.application().y());
            shell.window->contentItem()->setY(0);
        }
        shell.replaceExperience();
        CHECK(home() && host.textAllowed());
        nodes->car(ivx::CarState::Unknown);
        CHECK(wait([&] { return !host.textAllowed(); }) && !typing() && !keys.allowed);
    }
    std::puts("PASS the open cards on the screen: a touch keeps a card up, its time brings Home, closing stops nothing");

    // A non-fixture height distinguishes the real layout from requested
    // constants. Only the Qt scene is measured here, without a compositor.
    shell.window->resize(1280, 440);
    CHECK(wait([&] { return rect("application").height() == 378; }));
    host.minimize();
    CHECK(wait([&] { return !projection().appliedPersona; }));
    const auto observed = shell.layout.descriptor();
    CHECK(observed.application == rect("application") && observed.application.height() == 378);
    CHECK(observed.window == QRect(0, 0, 1280, 440) && observed.revision == projection().layoutRevision);
    CHECK(observed.application != shell.layout.application());
    std::puts("PASS layout acknowledgement uses measured Qt geometry after host resize");


    // The contract against a scripted peer (scripted-persona.sh): what a broken,
    // slow or lying component does to L8 and to her region. Short timings.
    using Placement = ivx::ui::PersonaComponent::Placement;
    const QString fixtureDir = qEnvironmentVariable("TEST_TMPDIR", "/tmp") + "/scripted";
    CHECK(QDir().mkpath(fixtureDir));
    auto mode = [&](const QByteArray& m) {
        QFile file(fixtureDir + "/mode");
        return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(m + "\n") > 0;
    };
    auto writeManifest = [&](const QString& name, const QJsonObject& m) {
        QFile file(fixtureDir + "/" + name);
        return file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(m).toJson()) > 0;
    };
    auto nudge = [&] { shell.window->setPosition(shell.window->position() + QPoint(2, 0)); };  // a new placement
    auto settled = [&] { return !projection().pendingPersona; };
    auto healthy = [&] { return nina.ready() && nina.placement() == Placement::Applied; };
    QJsonObject scripted{{"id", "nina"}, {"kind", "persona"}, {"contract", "ivx.persona/1"}, {"mandatory", true},
                         {"version", "0-scripted"}, {"appId", "ivx-nina"},
                         {"exec", QJsonArray{"/bin/sh", argv[12]}}, {"env", QJsonObject{{"NINA_FIXTURE_DIR", fixtureDir}}}};
    CHECK(writeManifest("scripted.json", scripted) && mode("ok"));
    nina.stop();
    CHECK(nina.state() == "none");
    CHECK(nina.load(fixtureDir + "/scripted.json", &personaError));
    nina.setTiming({2000, 600, 800});
    nina.start();
    CHECK(wait(healthy) && !nina.shown() && !projection().appliedPersona);  // minimized above

    // A visible answer with the wrong rectangle fails the restore; the layout
    // goes back to what her window shows. The hidden answer after it is right.
    CHECK(mode("wrong") && swap());
    CHECK(wait(settled) && !projection().appliedPersona);
    CHECK(host.status().contains("did not follow the layout") && host.status().contains("5,6 20x20"));
    CHECK(wait([&] { return item("orb")->isVisible() && rect("persona").isNull(); }));
    CHECK(wait([&] { return healthy() && !nina.shown(); }));
    QString line;
    const auto lines = QObject::connect(&host, &ivx::ui::PresentationHost::reported, &app, [&](const QString& l) { line = l; });
    CHECK(mode("ok") && swap());
    CHECK(wait([&] { return settled() && projection().appliedPersona; }));
    CHECK(nina.shown() && nina.appliedRect() == region());
    // The journal's line of the layout comes once her window has followed, both ways.
    CHECK(wait([&] { return line.contains(R"("nina":{"open":true,"rect":[)"); }));
    CHECK(swap() && wait([&] { return settled() && !projection().appliedPersona; }) && wait([&] { return line.contains(R"("nina":{"open":false,"rect":null})"); }));
    line.clear();
    CHECK(swap() && wait([&] { return settled() && projection().appliedPersona; }) && wait([&] { return line.contains(R"("nina":{"open":true,"rect":[)"); }));
    QObject::disconnect(lines);
    std::puts("PASS NINA-P03 a wrong rectangle fails the decision and the layout reverts");

    // A duplicate answer changes nothing and is not a second confirmation.
    int answers = 0;
    const auto counting = QObject::connect(&nina, &ivx::ui::PersonaComponent::applied, &app, [&] { ++answers; });
    const auto sentBefore = nina.revision();
    const auto scriptedPid = nina.pid();
    CHECK(mode("dup") && swap());
    CHECK(wait([&] { return settled() && !projection().appliedPersona; }));
    QTest::qWait(150);
    CHECK(answers == int(nina.revision() - sentBefore) && healthy() && nina.pid() == scriptedPid);
    QObject::disconnect(counting);

    // Moved while a restore waits: an answer for the superseded placement does
    // not confirm; only the latest one, at the new position, does.
    CHECK(mode("silent") && swap());
    CHECK(wait([&] { return nina.placement() == Placement::Pending && projection().pendingPersona; }));
    const auto waiting = nina.revision();
    CHECK(mode("stale"));
    nudge();
    CHECK(wait([&] { return nina.revision() > waiting; }));
    QTest::qWait(150);
    CHECK(nina.placement() == Placement::Pending && projection().pendingPersona && nina.pid() == scriptedPid);
    CHECK(mode("ok"));
    nudge();
    CHECK(wait([&] { return settled() && projection().appliedPersona; }));
    CHECK(nina.appliedRevision() == nina.revision() && nina.appliedRect() == region() && nina.pid() == scriptedPid);
    std::puts("PASS NINA-P04 duplicate and superseded answers never confirm a placement");

    // Alive but silent: the watchdog restarts her; the current intent (a restore
    // that superseded a minimize) settles on the layout alone, and the new
    // process is placed by the current layout, not by the superseded decision.
    const int restartsBefore = nina.restarts();
    CHECK(mode("silent") && swap());
    CHECK(wait([&] { return nina.placement() == Placement::Pending && projection().pendingPersona; }));
    CHECK(swap());
    QString fallbackWhileDown;
    CHECK(wait([&] {
        if (nina.restarts() > restartsBefore && fallbackWhileDown.isEmpty())
            fallbackWhileDown = item("persona.fallback")->property("text").toString();
        return nina.restarts() > restartsBefore;
    }));
    CHECK(nina.error().contains("not answered") && fallbackWhileDown == "Nina is restarting…");
    CHECK(wait(settled) && projection().appliedPersona && reaped(scriptedPid));
    CHECK(mode("ok"));
    CHECK(wait([&] { return healthy() && nina.shown() && nina.appliedRect() == region(); }));
    std::puts("PASS NINA-P05 a stalled component is restarted; L8 settles degraded; no stale decision replayed");

    // After a restart nothing from the previous process counts: a withheld
    // first answer leaves the placement pending until the watchdog acts. The
    // first one has as long as her ready line had: her window is still being made.
    const auto beforeKill = nina.pid();
    CHECK(mode("silent") && ::kill(beforeKill, SIGKILL) == 0);
    CHECK(wait([&] { return nina.ready() && nina.pid() != beforeKill; }));
    const auto withheld = nina.pid();
    QTest::qWait(1000);  // longer than timing.place
    CHECK(nina.placement() == Placement::Pending && nina.appliedRevision() == 0 && !nina.shown() && nina.pid() == withheld);
    CHECK(mode("ok"));
    CHECK(wait([&] { return healthy() && nina.shown() && nina.pid() != withheld; }, 6000));
    CHECK(nina.error().contains("not answered in 2000 ms"));
    std::puts("PASS NINA-P06 restart evidence is per process; a withheld answer is not confirmed");

    // Crashing right after ready: the backoff doubles to 4 s and resets only
    // after she stays healthy.
    QTest::qWait(900);
    int seen = nina.restarts();
    QList<int> delays;
    const auto tracking = QObject::connect(&nina, &ivx::ui::PersonaComponent::changed, &app, [&] {
        if (nina.restarts() > seen) { seen = nina.restarts(); delays << nina.backoff(); }
    });
    CHECK(mode("crash"));
    nudge();
    CHECK(wait([&] { return delays.size() >= 5; }, 9000));
    CHECK(delays.mid(0, 5) == QList<int>({250, 500, 1000, 2000, 4000}));
    CHECK(mode("ok"));
    CHECK(wait(healthy, 6000));
    QTest::qWait(900);  // healthy longer than timing.healthy
    CHECK(mode("crash"));
    nudge();
    CHECK(wait([&] { return delays.size() >= 6; }) && delays.last() == 250);
    CHECK(mode("ok") && wait(healthy));
    QObject::disconnect(tracking);
    std::puts("PASS NINA-P07 repeated post-ready crashes back off 0.25 s to 4 s; reset after sustained health");

    // Protocol violations: an over-long line, an unterminated flood, an answer
    // to a placement never sent. Each one restarts her.
    for (const QByteArray m : {"long", "flood", "future"}) {
        CHECK(wait(healthy));
        const int r = nina.restarts();
        CHECK(mode(m));
        nudge();
        CHECK(wait([&] { return nina.restarts() == r + 1; }));
        CHECK(mode("ok"));
    }
    CHECK(wait([&] { return healthy() && nina.shown(); }));
    std::puts("PASS NINA-P08 over-long, unterminated and foreign frames are protocol failures");

    // nopos (a Wayland client cannot see its own position): size and visibility
    // are checked; the position is the requested one, never claimed as observed.
    CHECK(nina.positionObserved());
    QTest::qWait(900);  // healthy: the backoff starts again at 0.25 s
    {
        const auto before = nina.pid();
        CHECK(mode("nopos") && ::kill(before, SIGKILL) == 0);
        CHECK(wait([&] { return healthy() && nina.pid() != before && nina.shown(); }, 6000));
    }
    CHECK(!nina.positionObserved() && nina.appliedRect() == region());
    CHECK(swap());
    CHECK(wait([&] { return settled() && !projection().appliedPersona; }));
    CHECK(mode("noposwrong") && swap());  // a wrong size still fails the decision
    CHECK(wait(settled) && !projection().appliedPersona && host.status().contains("-,- 20x20"));
    CHECK(wait([&] { return healthy() && !nina.shown(); }));
    CHECK(mode("nopos") && swap());
    CHECK(wait([&] { return settled() && projection().appliedPersona && nina.shown(); }));
    // Numbers after nopos, and "-" without it, are protocol failures.
    const int noposRestarts = nina.restarts();
    CHECK(mode("noposnumbers"));
    nudge();
    CHECK(wait([&] { return nina.restarts() == noposRestarts + 1; }));
    CHECK(mode("dash"));  // the next process: a plain ready, then "-"
    CHECK(wait([&] { return nina.restarts() == noposRestarts + 2; }, 6000));
    CHECK(mode("ok"));
    CHECK(wait([&] { return healthy() && nina.shown() && nina.positionObserved(); }, 6000));
    std::puts("PASS NINA-P10 nopos: size and visibility checked, position requested not observed");

    // Contract 2: her state is what the top bar shows, her asks are requests like our own buttons.
    CHECK(nina.mood().isEmpty() && !item("nina.away")->isVisible());
    CHECK(mode("state-hearing"));
    nudge();
    CHECK(wait([&] { return nina.mood() == "hearing" && item("orb")->property("mood") == "hearing"; }));
    CHECK(mode("state-away"));
    nudge();
    CHECK(wait([&] { return nina.mood() == "away"; }));
    CHECK(!item("nina.away")->isVisible());  // she is on the screen and says it herself
    CHECK(swap() && wait([&] { return settled() && item("nina.away")->isVisible(); }));
    CHECK(swap() && wait([&] { return settled() && projection().appliedPersona; }));
    CHECK((host.select("radio.full", "test"), wait([&] { return host.active() == "radio.full"; })));
    CHECK(mode("ask-home"));
    nudge();
    CHECK(wait([&] { return host.mode() == "home"; }) && projection().appliedPersona);
    CHECK(mode("ask-small"));
    nudge();
    CHECK(wait([&] { return settled() && !projection().appliedPersona && !nina.shown(); }));
    CHECK(rect("persona").isNull() && swap());
    CHECK(wait([&] { return settled() && projection().appliedPersona; }));
    const int twoRestarts = nina.restarts();
    CHECK(mode("ask-settings"));
    nudge();
    CHECK(wait([&] { return host.mode() == "settings"; }) && healthy() && nina.restarts() == twoRestarts);
    CHECK(click("launcher.home") && wait([&] { return host.mode() == "home" && host.card("radio"); }));
    {   // A hand in her own window turned to her: passed on as a tap on her orb is, and the screen stays as it is.
        int turned = 0;
        const auto told = QObject::connect(&host, &ivx::ui::PresentationHost::turnedToHer, [&] { ++turned; });
        CHECK(mode("ask-hear"));
        nudge();
        CHECK(wait([&] { return turned == 1; }) && wait(settled) && projection().appliedPersona && healthy() && nina.restarts() == twoRestarts);
        QObject::disconnect(told);
    }
    CHECK(mode("state-drunk"));  // no such word: a protocol failure, and what she said before is forgotten
    nudge();
    CHECK(wait([&] { return nina.restarts() == twoRestarts + 1 && nina.mood().isEmpty(); }));
    CHECK(mode("ok"));
    CHECK(wait([&] { return healthy() && nina.shown(); }, 6000));
    std::puts("PASS NINA-P11 contract 2: her state in the top bar, home, small and a tap on her on her asking");

    {   // Contract 4: after "speaks 3" the System UI says "speaks 4"; then her look (the person's choice) and the car's day or
        // night move the Appearance, as its two slots do. A line of it before the ready line, another word, another case or
        // more words is a protocol failure, and changes nothing.
        auto& look = shell.appearance;
        const auto heard = [&] {
            QFile file(fixtureDir + "/heard");
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };
        const int fourRestarts = nina.restarts();
        CHECK(wait([&] { return heard() == "speaks 2\nspeaks 3\nspeaks 4\n"; }) && healthy());  // one of contract 3 ignores it
        CHECK(look.choose("auto") && look.sense("NIGHT") && look.mode() == "night");
        const auto told = [&](const QByteArray& m, auto so) { return mode(m) && (nudge(), wait([&] { return so() && healthy(); })); };
        CHECK(told("daynight-day", [&] { return look.daylight() == "DAY" && look.mode() == "day" && shell.window->color() == QColor("#fdf6e3"); }));  // Auto follows it
        CHECK(told("look-dark", [&] { return look.choice() == "dark" && look.mode() == "night"; }));
        CHECK(told("daynight-night", [&] { return look.daylight() == "NIGHT"; }) && told("daynight-day", [&] { return look.daylight() == "DAY"; }));
        CHECK(look.mode() == "night");  // Dark holds against it
        CHECK(told("look-light", [&] { return look.choice() == "light" && look.mode() == "day"; }));
        CHECK(told("daynight-night", [&] { return look.daylight() == "NIGHT"; }) && look.mode() == "day");  // so does Light
        CHECK(told("look-auto", [&] { return look.choice() == "auto" && look.mode() == "night" && shell.window->color() == QColor("#002b36"); }));
        CHECK(nina.restarts() == fourRestarts);
        for (const QByteArray m : {"early-look-dark", "early-daynight-day", "look-Light", "look-light now", "daynight-DAY", "daynight-dusk"}) {
            const int r = nina.restarts();
            CHECK(mode(m));
            if (!m.startsWith("early-")) nudge();
            else CHECK(::kill(nina.pid(), SIGKILL) == 0 && wait([&] { return nina.restarts() > r; }));  // the next process says it before ready
            const int failed = r + (m.startsWith("early-") ? 2 : 1);
            CHECK(wait([&] { return nina.restarts() == failed; }) && nina.error().startsWith(QString::fromLatin1("unexpected line: " + m.mid(m.startsWith("early-") ? 6 : 0, 4))));
            CHECK(look.choice() == "auto" && look.daylight() == "NIGHT");
            CHECK(wait(healthy, 6000));
            QTest::qWait(900);  // healthy longer than timing.healthy: the backoff starts again at 0.25 s
        }
        std::puts("PASS NINA-P12 contract 4: speaks 4 after 3; her look and the car's day or night move the Appearance, Auto follows, "
                  "Light and Dark hold; early, unknown, wrong-case and longer lines are protocol failures");
    }

    {   // Attached (PLT-SUP step 2): her process is Theia's supervisor's, of her own user; she connects to the System UI,
        // which places her and speaks with her, and neither starts nor kills her. Her view stands in here, in this
        // process: a kill of her would end the test.
        const QString at = QString("/tmp/ivx-persona-%1.sock").arg(::getpid());  // a socket's path is short
        const passwd* me = ::getpwuid(::getuid());
        CHECK(me && ::getuid() != 0 && ::getpwnam("nobody"));
        const QString mine = QString::fromLocal8Bit(me->pw_name);
        QJsonObject attached{{"id", "nina"}, {"kind", "persona"}, {"contract", "ivx.persona/1"}, {"mandatory", true},
                             {"version", "0-attached"}, {"appId", "ivx-nina"}, {"attach", at}, {"user", mine}};
        auto refusedAs = [&](const QString& file, auto edit, const QString& expect) {
            auto m = attached;
            edit(m);
            ivx::ui::PersonaComponent other;
            const bool ok = writeManifest(file, m) && !other.load(fixtureDir + "/" + file, &personaError) && personaError.contains(expect);
            if (!ok) qCritical() << file << "->" << personaError;
            return ok;
        };
        CHECK(refusedAs("a-relative.json", [](QJsonObject& m) { m["attach"] = "persona.sock"; }, "absolute"));
        CHECK(refusedAs("a-exec.json", [&](QJsonObject& m) { m["exec"] = QJsonArray{argv[10]}; }, "in place of exec"));
        CHECK(refusedAs("a-root.json", [](QJsonObject& m) { m["user"] = "root"; }, "root's"));
        CHECK(refusedAs("a-nobody.json", [](QJsonObject& m) { m["user"] = "no-such-user-here"; }, "there is no user"));
        CHECK(refusedAs("a-nouser.json", [](QJsonObject& m) { m.remove("user"); }, "user must be"));

        // Her view, as a connection: what it heard, whether it was closed, how it answers a place.
        struct View {
            std::unique_ptr<QLocalSocket> s = std::make_unique<QLocalSocket>();
            QList<QByteArray> got;
            bool closed = false;
            QByteArray answer = "ok";  // ok: as asked; silent: no answer
            bool heard(const QByteArray& prefix) const {
                return std::any_of(got.begin(), got.end(), [&](const QByteArray& l) { return l.startsWith(prefix); });
            }
        };
        auto connectView = [&](View& v) {
            QObject::connect(v.s.get(), &QLocalSocket::readyRead, [&v] {
                while (v.s->canReadLine()) {
                    const auto l = v.s->readLine().trimmed();
                    v.got << l;
                    if (l.startsWith("place ") && v.answer == "ok") v.s->write("applied " + l.mid(6) + "\n");
                }
            });
            QObject::connect(v.s.get(), &QLocalSocket::disconnected, [&v] { v.closed = true; });
            v.s->connectToServer(at);
            return v.s->waitForConnected(1000);
        };
        auto ready = [](View& v) { v.s->write("ivx.persona/1 ready ivx-nina\n"); };
        const auto fallback = [&] { return item("persona.fallback")->property("text").toString(); };

        // A: only her user is taken; any other is told bye and closed, and the System UI goes on waiting for her.
        nina.stop();
        attached["user"] = "nobody";
        CHECK(writeManifest("a-other.json", attached) && nina.load(fixtureDir + "/a-other.json", &personaError));
        nina.setTiming({2000, 600, 800});
        nina.start();
        CHECK(QFileInfo(at).exists() && (QFileInfo(at).permissions() & (QFile::ReadOther | QFile::WriteOther)) == 0);
        {
            View stranger;
            CHECK(connectView(stranger));
            ready(stranger);
            CHECK(wait([&] { return stranger.closed; }) && stranger.heard("bye not nobody"));
            CHECK(!stranger.heard("speaks") && !nina.ready() && nina.state() == "starting" && nina.pid() == 0);
        }
        nina.stop();
        attached["user"] = mine;
        CHECK(writeManifest("a-mine.json", attached) && nina.load(fixtureDir + "/a-mine.json", &personaError));
        nina.start();
        // C (first half): she is floated before her first place: the System UI floats her on a change it shows ready
        // and not yet placed (main.cpp, AglShell::floating), and that comes before the place line.
        bool floatable = false;
        const auto watching = QObject::connect(&nina, &ivx::ui::PersonaComponent::changed, &app, [&] {
            if (nina.ready() && nina.placement() == Placement::Down) floatable = true;
        });
        auto view = std::make_unique<View>();
        CHECK(connectView(*view));
        CHECK(wait([&] { return nina.pid() == ::getpid(); }));  // SO_PEERCRED: who connected
        ready(*view);
        CHECK(wait([&] { return healthy() && nina.shown() && nina.appliedRect() == region(); }));
        CHECK(floatable && view->heard("speaks 4") && view->heard("pointer") && view->heard("place "));  // IVX_POINTER=1 here
        QObject::disconnect(watching);
        {   // a second one of hers while the first is open (she came again before her former end was seen): the newer
            // wins, from nothing; the older is closed without a bye, which would end her
            auto second = std::make_unique<View>();
            const int r = nina.restarts();
            CHECK(connectView(*second));
            CHECK(wait([&] { return view->closed; }) && !view->heard("bye") && nina.restarts() == r + 1 && !nina.ready());
            qunsetenv("IVX_POINTER");  // a car without a mouse: no arrow over her either
            ready(*second);
            CHECK(wait([&] { return healthy() && nina.shown() && nina.appliedRect() == region(); }) && !second->closed);
            CHECK(second->heard("speaks 4") && !second->heard("pointer"));
            qputenv("IVX_POINTER", "1");
            view = std::move(second);
        }
        std::puts("PASS NINA-P13 attached: her user alone is taken (SO_PEERCRED), floated before her first place; a newer "
                  "connection of hers replaces the older without a bye; told of the arrow as IVX_POINTER says");

        // B: a protocol failure is bye and a close, never a kill; the next connection starts from nothing.
        const int before = nina.restarts();
        view->s->write("hello\n");
        CHECK(wait([&] { return view->closed; }) && view->heard("bye unexpected line: hello"));
        CHECK(wait([&] { return nina.restarts() == before + 1 && nina.state() == "restarting"; }));
        CHECK(nina.error().startsWith("unexpected line: hello") && nina.pid() == 0);
        CHECK(wait([&] { return fallback() == "Nina is restarting…"; }));
        const auto oldRevision = nina.revision();
        view = std::make_unique<View>();
        view->answer = "silent";
        CHECK(connectView(*view));
        ready(*view);
        CHECK(wait([&] { return nina.ready() && nina.revision() > oldRevision; }));
        view->s->write(QString("applied %1 0 0 1 1 1\n").arg(oldRevision).toUtf8());  // the former connection's
        QTest::qWait(300);
        CHECK(!view->closed && nina.placement() == Placement::Pending && nina.appliedRevision() == 0 && !nina.shown());
        CHECK(wait([&] { return view->closed; }) && view->heard("bye placement") && nina.error().contains("not answered"));  // the watchdog: bye too
        CHECK(wait([&] { return nina.state() == "restarting"; }));
        std::puts("PASS NINA-P14 attached: a protocol failure is bye and a close, not a kill; nothing of a former connection counts");

        // C: her connection lost without a word (she ended): her region says she is restarting; when she is back she
        // is placed by the layout of now.
        view = std::make_unique<View>();
        CHECK(connectView(*view));
        ready(*view);
        CHECK(wait([&] { return healthy() && nina.shown(); }));
        const int lost = nina.restarts();
        view->s->abort();
        CHECK(wait([&] { return nina.restarts() == lost + 1 && fallback() == "Nina is restarting…"; }));
        view = std::make_unique<View>();
        CHECK(connectView(*view));
        ready(*view);
        CHECK(wait([&] { return healthy() && nina.shown() && nina.appliedRect() == region() && fallback().isEmpty(); }));
        // The System UI stops: her connection closes without bye (she connects again to the next one).
        nina.stop();
        CHECK(wait([&] { return view->closed; }) && !view->heard("bye") && nina.state() == "none");
        {   // while it stays stopped (her persona off), hers comes again: no bye, which would end her each time
            View again;
            connectView(again);  // refused at once: nobody listens
            ready(again);
            QTest::qWait(300);
            CHECK(!again.heard("bye") && again.s->state() != QLocalSocket::ConnectedState);
        }
        std::puts("PASS NINA-P15 attached: a lost connection is her restarting; back, she is placed by the layout of now; "
                  "the System UI's stop closes without bye");
        QFile::remove(at);
    }

    // An invalid manifest on the configured component: a state of its own, not
    // the shell-only mode; L8 still works on the layout alone.
    nina.stop();
    scripted["mandatory"] = false;
    CHECK(writeManifest("optional.json", scripted));
    CHECK(!nina.load(fixtureDir + "/optional.json", &personaError) && nina.state() == "invalid");
    CHECK(wait([&] { return item("persona.fallback")->property("text").toString() == "Nina is unavailable"; }));
    CHECK(swap());
    CHECK(wait([&] { return settled() && !projection().appliedPersona; }));
    CHECK(swap());
    CHECK(wait([&] { return settled() && projection().appliedPersona; }));
    std::puts("PASS NINA-P09 an invalid component manifest is a visible degraded state; L8 keeps working");

    CHECK(core.remove("broken"));
    const auto radioPid = core.backendPid("radio");
    CHECK(core.deactivate("radio"));
    CHECK(wait([&] { return core.state("radio") == State::Registered && reaped(radioPid); }));
    {   // A shell that begins with a small Nina, as it was kept: her sign opens her, with her own window and by a real click.
        QTemporaryDir dir;
        QFile kept(dir.filePath("system-ui.json"));
        CHECK(kept.open(QIODevice::WriteOnly) && kept.write("{\"nina\":\"small\"}") > 0);
        kept.close();
        for (int start = 0; start < 3; ++start) {
            ivx::ui::Shell next;
            CHECK(next.usePersona(manifestPath) && next.load());
            next.host.keep(kept.fileName());
            CHECK(QTest::qWaitForWindowExposed(next.window) && wait([&] { return next.persona.ready() && next.persona.placement() == ivx::ui::PersonaComponent::Placement::Applied; }));
            CHECK(!next.layout.personaExpanded() && !next.persona.shown() && !next.host.projection().desiredPersona);
            auto* sign = next.item("orb");
            CHECK(sign && sign->isVisible());
            QTest::mouseClick(next.window, Qt::LeftButton, {}, sign->mapToScene(sign->boundingRect().center()).toPoint());
            CHECK(wait([&] { return next.layout.personaExpanded() && next.persona.shown() && next.host.projection().appliedPersona; }));
            next.layout.minimize();  // on the screen she is small and the record has her open, however that came: it is a tap on what is seen
            CHECK(wait([&] { return sign->isVisible() && !next.persona.shown(); }) && next.host.projection().desiredPersona);
            QTest::mouseClick(next.window, Qt::LeftButton, {}, sign->mapToScene(sign->boundingRect().center()).toPoint());
            CHECK(wait([&] { return next.layout.personaExpanded() && next.persona.shown(); }));
            next.host.minimize();  // kept again for the next start
            CHECK(wait([&] { return !next.persona.shown() && !next.host.projection().appliedPersona; }));
        }
        std::puts("PASS UI-P02k a shell that begins with Nina small, three times: a click on her sign opens her");
    }
    return 0;
}

#include "main.moc"
