// IvxControl: nina-car as the IVX System UI's persona component (contract ivx.persona/1, ivx-hmi
// system-ui/PersonaComponent.h): her window, frameless, follows the System UI's `place` lines on stdin and reports
// each one `applied` on stdout. One line each way, UTF-8, at most 256 bytes:
//   her -> System UI, once her window exists:  ivx.persona/1 ready <appId> [nopos]
//   System UI -> her:  place <rev> <x> <y> <w> <h> <visible 0|1>      (global coordinates of her region)
//   her -> System UI:  applied <rev> <x> <y> <w> <h> <visible 0|1>    (shown: after the next frame; hidden: at once)
// nopos (under Wayland: the compositor places her by app id, and agl-compositor tells no client its position): her
// ready line ends in " nopos" and each applied carries "-" for x and y, with her real size and visibility (the user's
// decision, 2026-12-22: (b) now; a geometry event in agl-shell upstream, (a), later).
// Hidden, she keeps running (her stream, her state, her conversation); stdin closed: she ends within 1 s. She never
// restarts herself: the System UI does, with backoff.
// Contract 2's lines, hers only after the System UI has said that it takes them (it kills her for a line it does not
// know; she ignores one she does not know, so each side lands when it is ready):
//   System UI -> her, any time after her ready line:  speaks 2
//   her -> System UI:  state asleep|awake|hearing|speaking|away    at once, and at each change: what stands for her in
//                                                                  its bar shows (away: her core does not answer)
//   (ask home, ask settings: no longer said, as her picture has no home or gear: they are the top bar's; the owner,
//   24 December 2026. The System UI may go on taking them.)
//   her -> System UI:  ask small    her button: it hides her by `place ... 0`, as its own button did; she never
//                                   hides herself
//   her -> System UI:  ask hear     a hand on her own window turned to her: her face tapped, or her microphone switched on.
//                                   It changes nothing of hers; the car's audio service may let her ask for the microphone
//                                   again (after a call, a mute). Never said for anything but a hand
// Contract 3's line, after "speaks 3" (said beside "speaks 2"):
//   her -> System UI:  step left | step right    two fingers went that way over her window, or Ctrl and a drag (gesture/Swipe.h).
//                                   What comes of it is the System UI's: she neither hides nor sizes herself
// Contract 4's lines, after "speaks 4" (ivx-docs IVX-HMI-DAY v0.1 §2, revisor's ruling, 27 December 2026): day and night
// as her core has them (doorlook.h), for the System UI's Appearance (choose, sense):
//   her -> System UI:  look auto|light|dark      the person's choice in her settings: at once, and at each change
//   her -> System UI:  daynight day|night        the car's DayNightMode as her core heard it: at once once heard, and
//                                                at each change. Not said before it is heard (Auto stays dark there)
// Attached (--ivx-attach PATH; PLT-SUP step 2, revisor's yes, 28 December 2026): Theia's supervisor starts her, in her
// group beside her core, as her view's own user; she connects to the System UI at PATH and the lines are the same, on
// the connection. She is never shown before a place of this connection. The connection closed without a word (the
// System UI ended): she hides her window (gone for the compositor, so the next System UI floats her anew), runs on, and
// connects again, 0.25 s doubling to 4 s; on the new connection she says ready again and, after its "speaks", her state,
// look and day or night again. "bye <why>" (a protocol failure, the System UI's verdict): she ends, exit 1, and the
// supervisor starts her again. Nothing else ends her: a lost System UI is no fault of hers.
//   System UI -> her:  pointer      (attached only, after its "speaks") the screen has a mouse (its IVX_POINTER=1, which
//                                   her supervisor does not give her): her arrow is shown over her window as over its own
#pragma once
#include <QByteArray>
#include <QTimer>
#include <QList>
#include <QObject>
#include <QRect>
#include <QString>
#include <cstdio>
#include <functional>

class QLocalSocket;
class QQuickWindow;
class QSocketNotifier;

class IvxControl : public QObject {
  Q_OBJECT
public:
  static constexpr const char *Contract = "ivx.persona/1";
  // window: hers (frameless and app id set by the caller before it is created); in: the fd the lines come on (stdin);
  // out: where her lines go (stdout: nothing else may print there); stop: what ends her (stdin closed)
  // nopos: her position is not hers to know (the wayland platform: nopos(platformName))
  IvxControl(QQuickWindow *window, int in, FILE *out, std::function<void()> stop, bool nopos, QObject *parent = nullptr);
  // attached: she connects to the System UI at path; stop(1) on its bye
  IvxControl(QQuickWindow *window, const QString &path, std::function<void(int)> stop, bool nopos, QObject *parent = nullptr);
  static constexpr int FirstRetry = 250, LastRetry = 4000; // ms: a lost System UI, tried again
  bool attached() const { return socket_ != nullptr; }
  bool linked() const; // attached: connected now
  static bool nopos(const QString &platformName) { return platformName.startsWith(QLatin1String("wayland")); }
  void ready(const QString &appId); // her window exists: tell the System UI

  // one line from the System UI (without its newline): a place applied, "speaks 2" taken, anything else ignored
  void line(const QByteArray &line);

  bool asks() const { return two_; } // the System UI takes her asks and her state
  // what: one of Asks. false, and nothing said: the System UI does not take it, or it is no such word
  static inline const QList<QByteArray> Asks{"small", "hear"};
  bool ask(const QString &what);
  // a swipe over her window: 1 to the right, -1 to the left. To a System UI of contract 2 the one to the right is her button's "small"
  void step(int way);
  // what stands for her shows: asleep, awake, hearing, speaking, away. Said when it changes; kept until it is taken
  void state(const QByteArray &s);
  // contract 4: the person's choice (auto, light, dark) and the car's day or night (day, night), as her core tells
  // them. Said when it changes and the System UI speaks 4; kept until then. Another word is not said and changes nothing
  void look(const QByteArray &choice);
  void daynight(const QByteArray &mode);

signals:
  void asksChanged();
  void pointer(); // the System UI said its screen has a mouse

private:
  void readable();
  void feed(const char *chunk, qsizetype n); // lines as they come, either way
  void dial();      // attached: connect (again)
  void connected(); // attached: a new connection, from nothing
  void lost();      // attached: the connection gone without bye
  void report(); // the pending place, as the window now shows it
  void print(const QByteArray &line);
  void applied(quint64 rev, QPoint at, int w, int h, bool visible);

  QQuickWindow *window_;
  int in_;
  FILE *out_;
  std::function<void(int)> stop_;
  QLocalSocket *socket_ = nullptr; // attached
  QString path_;
  QTimer retry_;
  int wait_ = FirstRetry;
  bool bye_ = false;
  QByteArray appId_; // her ready line's, said again on each connection
  bool nopos_;
  QSocketNotifier *notifier_ = nullptr;
  QByteArray buffer_;
  bool skipping_ = false; // the rest of a line too long
  bool two_ = false;    // the System UI said "speaks 2"
  bool three_ = false;  // and "speaks 3"
  bool four_ = false;   // the System UI said "speaks 4"
  QByteArray look_, daynight_; // contract 4's last words ("": none yet)
  QByteArray state_;    // the last state given ("": none yet)
  quint64 pending_ = 0; // the place waiting for a frame (0: none)
  QRect placed_;        // what the pending place asked for
};
