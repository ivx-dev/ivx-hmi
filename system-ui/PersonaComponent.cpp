#include "PersonaComponent.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <algorithm>

namespace ivx::ui {

PersonaComponent::PersonaComponent(QObject* parent) : QObject(parent) {
    process_.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    backoff_.setSingleShot(true);
    readyTimeout_.setSingleShot(true);
    connect(&backoff_, &QTimer::timeout, this, &PersonaComponent::start);
    connect(&readyTimeout_, &QTimer::timeout, this, [this] {
        if (launching()) process_.kill();  // exited() restarts it
    });
    connect(&process_, &QProcess::readyReadStandardOutput, this, &PersonaComponent::readLines);
    connect(&process_, &QProcess::finished, this, &PersonaComponent::exited);
    connect(&process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) exited();
    });
}

PersonaComponent::~PersonaComponent() { stop(); }

bool PersonaComponent::load(const QString& path, QString* error) {
    auto fail = [error](const QString& why) { if (error) *error = why; return false; };
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return fail("cannot read " + path);
    const auto m = QJsonDocument::fromJson(file.readAll()).object();
    static const QRegularExpression id("\\A[a-z][a-z0-9_-]*\\z");
    const auto exec = m["exec"].toArray();
    if (m["contract"] != Contract || m["kind"] != "persona" || !id.match(m["id"].toString()).hasMatch() ||
        !id.match(m["appId"].toString()).hasMatch() || exec.isEmpty() || !exec[0].isString())
        return fail("not an " + QString(Contract) + " persona manifest");
    const QString program = exec[0].toString();
    if (QFileInfo(program).isRelative()) return fail("exec must be an absolute path: " + program);
    if (!QFileInfo(program).isExecutable()) return fail(program + " is not executable");
    const auto extra = m["env"].toObject();
    for (auto it = extra.begin(); it != extra.end(); ++it)
        if (!it.key().startsWith("NINA_") || !it.value().isString())
            return fail("env may set NINA_* strings only, not " + it.key());
    manifest_ = m;
    program_ = program;
    arguments_.clear();
    for (int i = 1; i < exec.size(); ++i) arguments_ << exec[i].toString();
    // A minimal environment: the session and display, and NINA_*; never the
    // System UI's library, plugin or QML paths (they would load another Qt).
    static const QStringList pass{"PATH", "HOME", "USER", "LANG", "LC_ALL", "XDG_RUNTIME_DIR",
                                  "WAYLAND_DISPLAY", "DISPLAY", "XAUTHORITY", "QT_QPA_PLATFORM",
                                  "QT_QUICK_BACKEND", "QT_QPA_FONTDIR", "QT_SCALE_FACTOR"};
    const auto system = QProcessEnvironment::systemEnvironment();
    QProcessEnvironment env;
    for (const auto& key : system.keys())
        if (pass.contains(key) || key.startsWith("NINA_")) env.insert(key, system.value(key));
    for (auto it = extra.begin(); it != extra.end(); ++it) env.insert(it.key(), it.value().toString());
    process_.setProcessEnvironment(env);
    return true;
}

void PersonaComponent::bind(QQuickWindow* window, QQuickItem* region) {
    window_ = window;
    region_ = region;
    // The region follows the layout and the window; placement follows the region.
    auto later = [this] { QMetaObject::invokeMethod(this, [this] { sync(); }, Qt::QueuedConnection); };
    if (window) {
        connect(window, &QWindow::xChanged, this, later);
        connect(window, &QWindow::yChanged, this, later);
        connect(window, &QWindow::visibleChanged, this, later);
    }
    if (region) {
        connect(region, &QQuickItem::xChanged, this, later);
        connect(region, &QQuickItem::yChanged, this, later);
        connect(region, &QQuickItem::widthChanged, this, later);
        connect(region, &QQuickItem::heightChanged, this, later);
        connect(region, &QQuickItem::visibleChanged, this, later);
    }
}

void PersonaComponent::set(const QString& state) {
    if (state_ == state) return;
    state_ = state;
    emit changed();
}

void PersonaComponent::start() {
    if (program_.isEmpty() || process_.state() != QProcess::NotRunning) return;
    stopping_ = false;
    sent_ = false;
    appliedVisible_ = false;
    set(restarts_ ? "restarting" : "starting");
    readyTimeout_.start(10000);
    process_.start(program_, arguments_);
}

void PersonaComponent::stop() {
    stopping_ = true;
    backoff_.stop();
    readyTimeout_.stop();
    if (process_.state() == QProcess::NotRunning) return;
    process_.closeWriteChannel();
    if (!process_.waitForFinished(1000)) {
        process_.kill();
        process_.waitForFinished(1000);
    }
}

void PersonaComponent::exited() {
    readyTimeout_.stop();
    appliedVisible_ = false;
    if (stopping_) return set("none");
    // Mandatory: always restart, with a bounded backoff (0.25 s doubling to 4 s).
    ++restarts_;
    const int delay = std::min(250 << std::min(failures_++, 4), 4000);
    set("restarting");
    backoff_.start(delay);
}

void PersonaComponent::readLines() {
    while (process_.canReadLine()) {
        const auto line = QString::fromUtf8(process_.readLine(257)).trimmed();
        const auto parts = line.split(' ', Qt::SkipEmptyParts);
        if (parts.size() == 3 && parts[0] == Contract && parts[1] == "ready" && launching()) {
            if (parts[2] != appId()) { process_.kill(); return; }
            readyTimeout_.stop();
            failures_ = 0;
            set("ready");
            sync();
        } else if (parts.size() == 7 && parts[0] == "applied" && ready()) {
            bool ok = true;
            QList<qlonglong> v;
            for (int i = 1; i < 7 && ok; ++i) v << parts[i].toLongLong(&ok);
            if (!ok || quint64(v[0]) > revision_ || quint64(v[0]) < appliedRevision_) continue;  // foreign or stale
            appliedRevision_ = quint64(v[0]);
            appliedRect_ = QRect(int(v[1]), int(v[2]), int(v[3]), int(v[4]));
            appliedVisible_ = v[5] != 0;
            emit changed();
            emit applied(appliedRevision_);
        }
    }
}

quint64 PersonaComponent::sync() {
    if (!ready()) return 0;
    QRect rect;
    bool visible = false;
    if (window_ && region_ && window_->isVisible() && region_->isVisible() && region_->width() > 0) {
        const auto scene = region_->mapRectToScene(QRectF(0, 0, region_->width(), region_->height())).toRect();
        rect = scene.translated(window_->position());
        visible = true;
    }
    if (sent_ && rect == sentRect_ && visible == sentVisible_) return revision_;
    sent_ = true;
    sentRect_ = rect;
    sentVisible_ = visible;
    ++revision_;
    const auto line = QString("place %1 %2 %3 %4 %5 %6\n").arg(revision_).arg(rect.x()).arg(rect.y())
                          .arg(rect.width()).arg(rect.height()).arg(visible ? 1 : 0);
    process_.write(line.toUtf8());
    return revision_;
}

}  // namespace ivx::ui
