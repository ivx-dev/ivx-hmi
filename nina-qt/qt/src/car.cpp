// nina-car: her car panel (CarPanel.qml) by itself, as a car's System UI hosts it (ivx: 320×400, a quarter of its screen):
// her own window, in a plain view here for a look and for a render to compare with the System UI's.
//   nina-car --panel ADDR [--token T]           her panel's gRPC (host:port or unix:/path; or NINA_GRPC)
//   nina-car --fake DIR [--talk] [--card]       her panel faked from DIR's *.protojson.json (the tests' fixtures), and a
//                                               host that takes her asks (said on stderr); --talk:
//                                               a short conversation in it, her reply as she says it; --card: her
//                                               tools' card open over her face
//   [--size 320x400] [--assets DIR] [--shot FILE.png [--after MS]]: the view drawn into FILE after MS (1500), then done
//   --ivx-control [--app-id ivx-nina]: the IVX System UI's persona component (contract ivx.persona/1, ivxcontrol.h):
//                                               her own frameless window, placed and shown by the System UI's lines
//                                               on stdin, reported on stdout; stdin closed: she ends
//   --ivx-attach PATH [--app-id ivx-nina]: the same, started by Theia's supervisor in her group (PLT-SUP step 2): she
//                                               connects to the System UI at PATH, again by herself when it ends;
//                                               its bye ends her (exit 1, the supervisor starts her again)
//   [--door unix:/path]: with --ivx-control, her pages' door (or NINA_PAGES), for day and night alone (doorlook.h):
//                                               contract 4's look and daynight. Without it neither is said
// Installed (the car build): her www and the module Nina are found beside her (../share/nina/www, the QML dir).
// Offscreen: QT_QPA_PLATFORM=offscreen; her face's shader needs QT_QUICK_BACKEND=rhi there (the software renderer draws
// her plain frames).
#include "Swipe.h"
#include "IvxLog.h"
#include "fakeport.h"
#include "ivxcontrol.h"
#include "presenter.h"
#ifdef NINA_QT_PROBE
#include "probe.h"
#endif
#ifdef NINA_QT_GRPC
#include "doorlook.h"
#include "grpcport.h"
#endif
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QQmlEngine>
#include <QQmlExtensionPlugin>
#include <QQuickStyle>
#include <QQuickView>
#include <QOpenGLFunctions>
#include <QOpenGLContext>
#include <algorithm>
#include <numeric>
#include <atomic>
#include <QQmlContext>
#include <QElapsedTimer>
#include <QTimer>
#include <chrono>
#include <cstdio>
#include <thread>
#include <unistd.h>

#ifndef NINA_QT_SHARED_MODULE
Q_IMPORT_QML_PLUGIN(NinaPlugin) // the module linked in (the desktop build); shared (the car's): found on the import path
#endif

// The swipe over her window that moves a border of the car's screen: seen before anything of hers.
class Steps : public QObject {
public:
  Steps(QQuickView *view, IvxControl *control)
      : QObject(control), swipe_(view, [](QPointF) { return 0; }, [control](int, int way) { control->step(way); }) {
    view->installEventFilter(this);
  }
  bool eventFilter(QObject *, QEvent *event) override { return swipe_.takes(event); }

private:
  ivx::Swipe swipe_;
};

static QJsonObject fixture(const QString &dir, const QString &name) {
  QFile f(dir + "/" + name);
  return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject{};
}

// a path relative to her binary (the car build's installed layout), if it is there
static QString besideHer(const char *rel) {
  const QString d = QDir(QCoreApplication::applicationDirPath()).absoluteFilePath(QString::fromUtf8(rel));
  return *rel && QDir(d).exists() ? QDir::cleanPath(d) : QString();
}

int main(int argc, char **argv) {
  ivx::log::start("nina_view"); // her log through Theia's logger, Qt's and QML's messages with it (log/IvxLog.h)
  QGuiApplication app(argc, argv);
  QGuiApplication::setApplicationName("nina-car");
  QQuickStyle::setStyle("Basic");
  QCommandLineParser cl;
  cl.setApplicationDescription("Nina's car panel (CarPanel), by itself");
  cl.addHelpOption();
  cl.addOption({"panel", "her panel's gRPC address", "addr", qEnvironmentVariable("NINA_GRPC")});
  cl.addOption({"token", "her panel's token", "token", qEnvironmentVariable("NINA_TOKEN")});
  cl.addOption({"fake", "her panel faked from DIR's fixtures", "dir"});
  cl.addOption({"talk", "with --fake: a short conversation"});
  cl.addOption({"card", "with --fake: her tools' card open (the fixtures' screen record)"});
  QString www = besideHer(NINA_ASSETS_REL);
  if (www.isEmpty()) www = QString::fromUtf8(NINA_ASSETS_DIR);
  cl.addOption({"assets", "her screens' www", "dir", qEnvironmentVariable("NINA_ASSETS", www)});
  cl.addOption({"size", "the panel's size", "WxH", "320x400"});
  cl.addOption({"shot", "draw the view into FILE.png and end", "file"});
  cl.addOption({"after", "the shot after MS", "ms", "1500"});
  cl.addOption({"look", "her look: none (as before the scheme, to compare), day or night (else the System UI's)", "mode"});
  cl.addOption({"look-sweep", "her head looks right, left and back without end (to see it, or to measure drawing)"});
  cl.addOption({"fps", "measure drawing for S seconds after --after: frames, their intervals, render time; then end", "s"});
  cl.addOption({"ivx-control", "the IVX System UI's persona component (ivx.persona/1 on stdin/stdout)"});
  cl.addOption({"ivx-attach", "the same, connected to the System UI at PATH (her supervisor starts her)", "path"});
  cl.addOption({"app-id", "with --ivx-control: her window's app id (Wayland app_id)", "id", "ivx-nina"});
  cl.addOption({"door", "with --ivx-control: her pages' door (unix:/path), for day and night alone", "addr", qEnvironmentVariable("NINA_PAGES")});
  cl.process(app);
  const bool ivx = cl.isSet("ivx-control") || cl.isSet("ivx-attach");
  if (ivx) QGuiApplication::setDesktopFileName(cl.value("app-id")); // before her window: agl-shell places her by it
  // a car has no mouse: no arrow over her, as over IVX's own screen (IVX_POINTER=1: a bench that has one; attached, the
  // System UI's "pointer" says it, since her supervisor gives her not its variable)
  bool blank = ivx && qEnvironmentVariable("IVX_POINTER") != "1";
  if (blank) QGuiApplication::setOverrideCursor(Qt::BlankCursor);

  Port *port = nullptr;
  FakePort *fake = nullptr;
  if (cl.isSet("fake")) {
    fake = new FakePort(&app);
    const QString d = cl.value("fake");
    fake->setState(fixture(d, "state.protojson.json"));
    if (cl.isSet("card")) { // a card of her tools open over her face (the fixtures' screen record)
      fake->setCard("host", fixture(d, "host-card.protojson.json").value("uiCard").toObject().value("card").toObject());
      fake->write(fixture(d, "ascreen.protojson.json"), false);
    }
    port = fake;
  }
#ifdef NINA_QT_GRPC
  else if (!cl.value("panel").isEmpty()) port = new GrpcPort(cl.value("panel"), cl.value("token"), &app);
#endif
  if (!port) { qCritical("nina-car: --panel ADDR (or NINA_GRPC), or --fake DIR"); return 2; }
  auto *p = new Presenter(port, QUrl::fromLocalFile(QDir(cl.value("assets")).absolutePath() + "/"), &app);
  Presenter::setInstance(p);
  p->start();
  if (fake) { // a look as a car shows her: a host that takes her two asks, here only told on stderr
    p->setHostAsks(true);
    QObject::connect(p, &Presenter::hostAsk, &app, [](const QString &what) { qInfo("nina-car: asked of her host: %s", qPrintable(what)); });
  }
  if (fake && cl.isSet("talk")) { // a person's turn, her reply as she says it, and the next turn of theirs
    QTimer::singleShot(300, fake, [fake] {
      fake->push({{"turn", QJsonObject{{"text", "How long to the office?"}}}});
      fake->push({{"said", QJsonObject{{"text", "Twenty-four minutes, "}}}});
      fake->push({{"said", QJsonObject{{"text", "with light traffic on the ring road."}}}});
      fake->push({{"replyDone", QJsonObject{{"said", "Twenty-four minutes, with light traffic on the ring road."}}}});
      fake->push({{"turn", QJsonObject{{"text", "Will it rain when I get there?"}}}}); // read-only: the car acts on nothing
      fake->push({{"said", QJsonObject{{"text", "Not before evening: dry until nine."}}}});
    });
  }

  const QStringList wh = cl.value("size").split('x');
  QQuickView view;
  view.rootContext()->setContextProperty("NinaLookOff", cl.value("look") == "none");
  view.rootContext()->setContextProperty("NinaLookSweep", cl.isSet("look-sweep"));
  view.setResizeMode(QQuickView::SizeRootObjectToView);
  view.setColor(Qt::black);
  view.resize(wh.value(0).toInt(), wh.value(1).toInt());
  if (const QString qml = besideHer(NINA_QML_REL); !qml.isEmpty()) view.engine()->addImportPath(qml);
  view.loadFromModule("Nina", "CarPanel");
  if (view.status() == QQuickView::Error) return 1;
  if (ivx) { // her window exists, hidden until the System UI places it
    view.setFlags(Qt::Window | Qt::FramelessWindowHint);
    view.setTitle(cl.value("app-id"));
    view.create();
    const auto stop = [&app](int code) {
      std::thread([code] { // ended within 1 s, whatever her shutdown does
        std::this_thread::sleep_for(std::chrono::milliseconds(900));
        ::_exit(code);
      }).detach();
      app.exit(code);
    };
    const bool nopos = IvxControl::nopos(QGuiApplication::platformName());
    auto *control = cl.isSet("ivx-attach") ? new IvxControl(&view, cl.value("ivx-attach"), stop, nopos, &app)
                                           : new IvxControl(&view, STDIN_FILENO, stdout, [stop] { stop(0); }, nopos, &app);
    // contract 2: what stands for her in the System UI's bar shows her mood, and her picture's home and "small"
    // buttons are its doing (shown by the view only while it takes them)
    control->state(p->mood().toLatin1());
    QObject::connect(p, &Presenter::moodChanged, control, [p, control] { control->state(p->mood().toLatin1()); });
    QObject::connect(control, &IvxControl::asksChanged, p, [p, control] { p->setHostAsks(control->asks()); });
    QObject::connect(p, &Presenter::hostAsk, control, [control](const QString &what) { control->ask(what); });
    new Steps(&view, control);
    p->setScreenMode(DoorLook::screenMode("", "")); // the System UI's Auto: dark until day or night is heard
    QObject::connect(control, &IvxControl::pointer, &app, [&blank, p] {
      if (blank) QGuiApplication::restoreOverrideCursor();
      blank = false;
      p->setPointer(true); // the screen's word, not only her environment's
    });
#ifdef NINA_QT_GRPC
    // contract 4: day and night as her core has them, read at her pages' door, which in a car carries this alone
    if (const QString door = cl.value("door"); !door.isEmpty()) {
      auto *look = new DoorLook(DoorLook::grpc(door, &app), &app);
      QObject::connect(look, &DoorLook::lookChanged, control, [look, control] { control->look(look->choice()); });
      QObject::connect(look, &DoorLook::daynightChanged, control, [look, control] { control->daynight(look->daynight()); });
      const auto mode = [look, p] { p->setScreenMode(look->screenMode()); };
      QObject::connect(look, &DoorLook::lookChanged, p, mode);
      QObject::connect(look, &DoorLook::daynightChanged, p, mode);
      look->start();
    }
#endif
    control->ready(cl.value("app-id"));
    return app.exec();
  }
  if (const QString l = cl.value("look"); l == "day" || l == "night") p->setScreenMode(l);   // as the System UI says it
  view.show();
#ifdef NINA_QT_PROBE
  Probe::start(&view, &app); // the test probe (desktop build; on only with NINA_QT_PROBE=127.0.0.1:PORT)
#endif
  if (cl.isSet("fps")) { // frames swapped, their intervals and the render thread's time per frame, over S seconds
    struct Fps { QElapsedTimer t, r; QList<double> gaps; std::atomic<qint64> renderNs{0}; std::atomic<int> rendered{0}; qint64 last = -1; bool on = false; };
    auto *m = new Fps;
    QObject::connect(&view, &QQuickWindow::beforeRendering, &view, [m] { if (m->on) m->r.start(); }, Qt::DirectConnection);
    QObject::connect(&view, &QQuickWindow::afterRendering, &view, [m] {
      if (!m->on || !m->r.isValid()) return;
      // the frame truly drawn, not only handed over: OpenGL's queue finished before the time is read
      if (QOpenGLContext *gl = QOpenGLContext::currentContext()) gl->functions()->glFinish();
      m->renderNs += m->r.nsecsElapsed(); ++m->rendered; }, Qt::DirectConnection);
    QObject::connect(&view, &QQuickWindow::frameSwapped, &view, [m] {
      if (!m->on) return;
      const qint64 now = m->t.nsecsElapsed();
      if (m->last >= 0) m->gaps << (now - m->last) / 1e6;
      m->last = now; }, Qt::DirectConnection);
    const int secs = cl.value("fps").toInt();
    QTimer::singleShot(cl.value("after").toInt(), &app, [m] { m->t.start(); m->on = true; });
    QTimer::singleShot(cl.value("after").toInt() + secs * 1000, &app, [m, secs, &app, &cl] {
      m->on = false;
      QList<double> g = m->gaps; std::sort(g.begin(), g.end());
      const double mean = g.isEmpty() ? 0 : std::accumulate(g.begin(), g.end(), 0.0) / g.size();
      const double p95 = g.isEmpty() ? 0 : g.at(qMin<qsizetype>(g.size() - 1, g.size() * 95 / 100));
      const int n = m->rendered;
      std::printf("nina-car fps: look %s, %.1f frames/s over %d s, interval mean %.1f ms p95 %.1f ms max %.1f ms, render %.2f ms/frame\n",
                  qPrintable(cl.value("look").isEmpty() ? QStringLiteral("scheme") : cl.value("look")), (g.size() + 1) / double(secs), secs,
                  mean, p95, g.isEmpty() ? 0 : g.last(), n ? m->renderNs / 1e6 / n : 0);
      std::fflush(stdout);
      app.exit(0);
    });
  }
  if (cl.isSet("shot")) {
    const QString file = cl.value("shot");
    QTimer::singleShot(cl.value("after").toInt(), &app, [&view, &app, file] {
      const bool ok = view.grabWindow().save(file);
      if (!ok) qCritical("nina-car: %s not written", qPrintable(file));
      app.exit(ok ? 0 : 1);
    });
  }
  return app.exec();
}
