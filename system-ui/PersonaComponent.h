#pragma once

#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QProcess>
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
//   manifest: {"id", "kind": "persona", "contract": "ivx.persona/1", "mandatory",
//              "version", "appId", "exec": [program, args...], "env": {...}}
//              The program is an absolute path. The component's environment is
//              not the System UI's: only the display/session variables below and
//              NINA_* pass through, and the manifest may set NINA_* keys only
//              (no LD_*, QT_PLUGIN_PATH or QML paths from a manifest).
//              Passed through: PATH HOME USER LANG LC_ALL XDG_RUNTIME_DIR
//              WAYLAND_DISPLAY DISPLAY XAUTHORITY QT_QPA_PLATFORM
//              QT_QUICK_BACKEND QT_QPA_FONTDIR QT_SCALE_FACTOR, and NINA_*
//              (her token comes this way, from L8's environment).
//   component -> System UI, once its window exists:  ivx.persona/1 ready <appId>
//   System UI -> component:  place <rev> <x> <y> <w> <h> <visible 0|1>
//                            (global coordinates of the persona region)
//   component -> System UI, once the window shows it: applied <rev> <x> <y> <w> <h> <visible 0|1>
//   The System UI closes stdin to stop the component, and kills it after 1 s.
//   Under AGL the compositor positions the window by appId (agl-shell); the
//   component still applies size and visibility and reports them.
class PersonaComponent : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString state READ state NOTIFY changed FINAL)  // none|starting|ready|restarting
    Q_PROPERTY(QString name READ name NOTIFY changed FINAL)
    Q_PROPERTY(bool shown READ shown NOTIFY changed FINAL)     // the component reports its window shown
    Q_PROPERTY(int restarts READ restarts NOTIFY changed FINAL)

public:
    static constexpr auto Contract = "ivx.persona/1";

    explicit PersonaComponent(QObject* parent = nullptr);
    ~PersonaComponent() override;

    bool load(const QString& manifestPath, QString* error = nullptr);
    void bind(QQuickWindow* window, QQuickItem* region);
    void start();
    void stop();

    QString state() const { return state_; }
    QString name() const { return manifest_["id"].toString(); }
    QString appId() const { return manifest_["appId"].toString(); }
    bool ready() const { return state_ == "ready"; }
    bool shown() const { return ready() && appliedVisible_; }
    int restarts() const { return restarts_; }
    qint64 pid() const { return process_.processId(); }
    QRect appliedRect() const { return appliedRect_; }
    quint64 appliedRevision() const { return appliedRevision_; }

    // Measure the region and send it if it changed. Returns the revision the
    // component must report applied for the current placement (0: not running).
    quint64 sync();
    bool placed(quint64 revision) const { return ready() && appliedRevision_ >= revision; }

signals:
    void changed();
    void applied(quint64 revision);

private:
    void readLines();
    void exited();
    void set(const QString& state);
    bool launching() const { return state_ == "starting" || state_ == "restarting"; }

    QJsonObject manifest_;
    QString program_;
    QStringList arguments_;
    QProcess process_;
    QTimer backoff_, readyTimeout_;
    QPointer<QQuickWindow> window_;
    QPointer<QQuickItem> region_;
    QString state_ = "none";
    bool stopping_ = false;
    int restarts_ = 0, failures_ = 0;
    quint64 revision_ = 0, appliedRevision_ = 0;
    QRect sentRect_, appliedRect_;
    bool sentVisible_ = false, appliedVisible_ = false, sent_ = false;
};

}  // namespace ivx::ui
