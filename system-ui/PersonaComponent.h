#pragma once

#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRect>
#include <QTimer>

namespace ivx::ui {

// The persona component (Nina): mandatory, started with L8 when the System UI
// starts, not discovered by Core. It is a separate process with its own window,
// so it is updated (Mender) and restarted independently of the System UI. The
// System UI places that window over its persona region and shows or hides it.
//
// Contract ivx.persona/1 (one line each way, UTF-8, at most 256 bytes):
//   manifest: {"id", "kind": "persona", "contract": "ivx.persona/1", "mandatory": true,
//              "version", "appId", "exec": [program, args...], "env": {...}}
//              Exactly these keys ("env" optional). The program is an absolute
//              path; every exec entry is a string. The component's environment is
//              not the System UI's: only the display/session variables below and
//              NINA_* pass through, and the manifest may set NINA_* strings only
//              (no LD_*, QT_PLUGIN_PATH or QML paths from a manifest). A component
//              that needs its own library path ships its own launcher.
//              Passed through: PATH HOME USER LANG LC_ALL XDG_RUNTIME_DIR
//              WAYLAND_DISPLAY DISPLAY XAUTHORITY QT_QPA_PLATFORM
//              QT_QUICK_BACKEND QT_QPA_FONTDIR QT_SCALE_FACTOR, and NINA_*
//              (her token comes this way, from L8's environment). NINA_* leaves
//              the System UI's own environment when the manifest is loaded, so
//              no other child (feature backends) inherits it.
//   component -> System UI, once its window exists:  ivx.persona/1 ready <appId> [nopos]
//              nopos: it cannot see its own global position (a Wayland client);
//              its applied lines then carry "-" for x and y, never numbers.
//   System UI -> component:  place <rev> <x> <y> <w> <h> <visible 0|1>
//                            (global coordinates of the persona region)
//   component -> System UI, once the window shows it: applied <rev> <x> <y> <w> <h> <visible 0|1>
//              Only the latest place counts. A visible reply must report the
//              rectangle that was sent (with nopos: its size); a hidden one may
//              keep any geometry. With nopos the position is the requested one,
//              not observed (positionObserved false): under AGL the System UI
//              asks agl-shell for it (set_app_float before the start, moves only
//              after app_state started) until the compositor reports geometry.
//              Older revisions only show liveness; a newer one, a malformed or
//              over-long line, or a reply that is not given in time (placement
//              watchdog) is a protocol failure: the component is killed and
//              restarted, with a backoff that resets only after it stays healthy.
//   Contract 2, additions that a component may leave out:
//   System UI -> component, after its ready line:  speaks 2
//              A component of contract 1 ignores it, and says none of these:
//   component -> System UI:  state asleep|awake|hearing|speaking|away   what stands for her in the top bar shows it
//   component -> System UI:  ask home | ask small | ask settings | ask hear    her buttons were tapped: a request like the System UI's own
//              buttons; hear: a hand on her window turned to her, as on her orb. She is hidden by place, never by herself. Another word is a protocol failure.
//   Contract 3, as 2 (after its line "speaks 2" the System UI says "speaks 3"):
//   component -> System UI:  step left | step right    two fingers went that way over her window (gesture/Swipe.h). What comes of it is
//              the System UI's to say, as of a swipe over its own
//   Contract 4, as 3 (after its line "speaks 3" the System UI says "speaks 4"):
//   component -> System UI:  look auto|light|dark    the person's appearance (Settings › Appearance, kept in her profile):
//              Appearance::choose. Light and Dark hold against day and night; Auto follows it
//   component -> System UI:  daynight day|night      the car's VSS Vehicle.Cabin.Infotainment.HMI.DayNightMode, as she hears
//              it by her vehicle link: Appearance::sense(DAY|NIGHT). Another word, another case or more words is a protocol failure
//   The System UI closes stdin to stop the component, and kills it after 1 s.
//   Attached (Theia's supervisor starts her, PLT-SUP step 2; revisor's yes, 28 December 2026): the manifest names
//              "attach": an absolute path, and "user": hers, in place of "exec" and "env". The System UI listens there
//              (0660) and takes connections from that user alone (SO_PEERCRED; never by group); a newer one of hers replaces
//              the older, closed without a word (only her processes carry her uid; a bye would end her). The lines
//              are the same, on the connection. Each connection starts from nothing, as a new process does. A
//              protocol failure is no kill (her process is the supervisor's, of another user): the System UI says
//              "bye <why>" and closes; she ends on it and the supervisor starts her again. A closed connection
//              without bye is the System UI gone: she hides her window and connects again by herself. Her region
//              says she is restarting until she does. The System UI neither starts nor watches her process.
//   Under AGL the compositor positions the window by appId (agl-shell); the
//   component still applies size and visibility and reports them.
class PersonaComponent : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString state READ state NOTIFY changed FINAL)  // none|invalid|starting|ready|restarting
    Q_PROPERTY(QString name READ name NOTIFY changed FINAL)
    Q_PROPERTY(QString error READ error NOTIFY changed FINAL)  // why the manifest or the last placement failed
    Q_PROPERTY(bool shown READ shown NOTIFY changed FINAL)     // the component reports its window shown
    Q_PROPERTY(QString mood READ mood NOTIFY changed FINAL)    // her state line; empty: she has not said
    Q_PROPERTY(int restarts READ restarts NOTIFY changed FINAL)
    Q_PROPERTY(bool positionObserved READ positionObserved NOTIFY changed FINAL)  // false: requested only (nopos)

public:
    static constexpr auto Contract = "ivx.persona/1";
    // The latest placement, as this process of the component answered it.
    enum class Placement { Down, Pending, Applied, Failed };
    struct Timing { int ready = 10000, place = 2000, healthy = 10000; };  // ms; a process's first placement has as long as its ready line

    explicit PersonaComponent(QObject* parent = nullptr);
    ~PersonaComponent() override;

    // Reads and checks a manifest. A refused manifest leaves the component
    // "invalid" (configured but unusable), distinct from having none.
    bool load(const QString& manifestPath, QString* error = nullptr);
    void bind(QQuickWindow* window, QQuickItem* region);
    void start();
    void stop();
    void setTiming(Timing timing) { timing_ = timing; }

    QString state() const { return state_; }
    QString name() const { return manifest_["id"].toString(QStringLiteral("nina")); }
    QString appId() const { return manifest_["appId"].toString(); }
    QString error() const { return error_; }
    bool ready() const { return state_ == "ready"; }
    bool shown() const { return ready() && appliedVisible_; }
    QString mood() const { return mood_; }
    int restarts() const { return restarts_; }
    int backoff() const { return backoffDelay_; }  // the last restart delay, ms
    qint64 pid() const { return attached() ? peerPid_ : process_.processId(); }
    bool attached() const { return !attach_.isEmpty(); }  // her process is not ours: she connects (the manifest's "attach")
    QRect appliedRect() const { return appliedRect_; }  // with nopos: the requested position, the reported size
    bool positionObserved() const { return positionObserved_; }
    quint64 revision() const { return revision_; }            // the latest place sent
    quint64 appliedRevision() const { return confirmed_; }    // confirmed by this process (0: none)
    Placement placement() const;

    // The region now, in global coordinates; empty while it is not shown.
    QRect region() const;

    // Measure the region and send it if it changed (or was never sent to this
    // process). Returns the latest revision, 0 when the component is not ready.
    quint64 sync();

signals:
    void changed();
    void asked(const QString& what);  // home | small | settings | hear
    void stepped(const QString& way);  // left | right
    void looked(const QString& choice);  // auto | light | dark
    void daynight(const QString& daylight);  // DAY | NIGHT
    void applied(quint64 revision);  // the latest placement was answered (validly or not)

private:
    void readLines();
    void exited();
    void accepted();     // attached: a connection came
    void disconnected(); // attached: hers went (bye said, or she ended)
    QIODevice* io();     // where her lines come and go: her process's stdin and stdout, or her connection
    void violation(const QString& why);  // protocol failure: kill, exited() restarts; attached: bye and close
    void set(const QString& state);
    bool launching() const { return state_ == "starting" || state_ == "restarting"; }

    QJsonObject manifest_;
    QString program_, error_;
    QStringList arguments_;
    QProcessEnvironment environment_;
    QProcess process_;
    QString attach_, user_;          // attached: her socket's path, her user
    uint userId_ = 0;                // her user's uid
    QLocalServer server_;
    QPointer<QLocalSocket> socket_;  // her connection, while she has one
    qint64 peerPid_ = 0;
    QTimer backoff_, readyTimeout_, placeTimeout_, healthy_;
    Timing timing_;
    QPointer<QQuickWindow> window_;
    QPointer<QQuickItem> region_;
    QString state_ = "none", mood_;
    bool stopping_ = false, killing_ = false, positionObserved_ = true;
    int restarts_ = 0, failures_ = 0, backoffDelay_ = 0;
    quint64 revision_ = 0, confirmed_ = 0, failed_ = 0;
    QRect sentRect_, appliedRect_;
    bool sentVisible_ = false, appliedVisible_ = false, sent_ = false;
};

}  // namespace ivx::ui
