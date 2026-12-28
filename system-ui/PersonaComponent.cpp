#include "PersonaComponent.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QtGlobal>
#include <algorithm>
#include <pwd.h>
#include <sys/socket.h>

namespace ivx::ui {

namespace {
constexpr qint64 MaxLine = 256;      // bytes, without the newline
constexpr qint64 MaxBacklog = 4096;  // unwritten bytes to the component

// The component's environment: the session and display, and NINA_*; never the
// System UI's library, plugin or QML paths (they would load another Qt). NINA_*
// is taken out of the System UI's own environment into this store at each load:
// the credential is scoped to the component, no other child inherits it.
QProcessEnvironment componentEnvironment() {
    static QProcessEnvironment credentials;
    static const QStringList pass{"PATH", "HOME", "USER", "LANG", "LC_ALL", "XDG_RUNTIME_DIR",
                                  "WAYLAND_DISPLAY", "DISPLAY", "XAUTHORITY", "QT_QPA_PLATFORM",
                                  "QT_QUICK_BACKEND", "QT_QPA_FONTDIR", "QT_SCALE_FACTOR", "IVX_POINTER"};
    const auto system = QProcessEnvironment::systemEnvironment();
    QProcessEnvironment env;
    for (const auto& key : system.keys()) {
        if (pass.contains(key)) env.insert(key, system.value(key));
        if (key.startsWith("NINA_")) {
            credentials.insert(key, system.value(key));
            qunsetenv(key.toLocal8Bit().constData());
        }
    }
    for (const auto& key : credentials.keys()) env.insert(key, credentials.value(key));
    return env;
}
}  // namespace

PersonaComponent::PersonaComponent(QObject* parent) : QObject(parent) {
    process_.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    for (auto* timer : {&backoff_, &readyTimeout_, &placeTimeout_, &healthy_}) timer->setSingleShot(true);
    connect(&backoff_, &QTimer::timeout, this, &PersonaComponent::start);
    connect(&readyTimeout_, &QTimer::timeout, this, [this] {
        if (launching()) violation(QString("no ready line in %1 ms").arg(timing_.ready));
    });
    connect(&placeTimeout_, &QTimer::timeout, this, [this] {
        if (placement() == Placement::Pending)
            violation(QString("placement %1 not answered in %2 ms").arg(revision_).arg(placeTimeout_.interval()));
    });
    connect(&healthy_, &QTimer::timeout, this, [this] { failures_ = 0; });  // stayed up: backoff resets
    connect(&server_, &QLocalServer::newConnection, this, &PersonaComponent::accepted);
    connect(&process_, &QProcess::readyReadStandardOutput, this, &PersonaComponent::readLines);
    connect(&process_, &QProcess::finished, this, &PersonaComponent::exited);
    connect(&process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) exited();
        else if (e == QProcess::WriteError || e == QProcess::ReadError) violation(process_.errorString());
    });
}

PersonaComponent::~PersonaComponent() { stop(); }

bool PersonaComponent::load(const QString& path, QString* error) {
    const auto base = componentEnvironment();  // first: NINA_* leaves the System UI even if this fails
    auto fail = [&](const QString& why) {
        manifest_ = {};
        program_.clear();
        error_ = why;
        if (error) *error = why;
        set("invalid");
        emit changed();
        return false;
    };
    if (process_.state() != QProcess::NotRunning || server_.isListening()) return fail("load while running");
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return fail("cannot read " + path);
    QJsonParseError parse;
    const auto doc = QJsonDocument::fromJson(file.readAll(), &parse);
    if (parse.error != QJsonParseError::NoError || !doc.isObject()) return fail("not a JSON object: " + path);
    const auto m = doc.object();
    static const QStringList keys{"id", "kind", "contract", "mandatory", "version", "appId", "exec", "env", "attach", "user"};
    for (auto it = m.begin(); it != m.end(); ++it)
        if (!keys.contains(it.key())) return fail("unknown manifest key " + it.key());
    static const QRegularExpression id("\\A[a-z][a-z0-9_-]*\\z");
    if (m["contract"] != Contract || m["kind"] != "persona") return fail("not an " + QString(Contract) + " persona manifest");
    if (!id.match(m["id"].toString()).hasMatch()) return fail("id must match [a-z][a-z0-9_-]*");
    if (!id.match(m["appId"].toString()).hasMatch()) return fail("appId must match [a-z][a-z0-9_-]*");
    if (m["mandatory"] != QJsonValue(true)) return fail("a persona component is mandatory: \"mandatory\": true");
    if (!m["version"].isString() || m["version"].toString().trimmed().isEmpty()) return fail("version must be a non-empty string");
    attach_.clear();
    user_.clear();
    if (m.contains("attach") || m.contains("user")) {  // attached: her process is the supervisor's, she connects
        if (m.contains("exec") || m.contains("env")) return fail("attach and user stand in place of exec and env, not beside them");
        const auto at = m["attach"].toString();
        if (!m["attach"].isString() || QFileInfo(at).isRelative()) return fail("attach must be an absolute path");
        static const QRegularExpression who("\\A[a-z_][a-z0-9_.-]*\\z");
        const auto user = m["user"].toString();
        if (!m["user"].isString() || !who.match(user).hasMatch()) return fail("user must be her user's name");
        const passwd* pw = ::getpwnam(user.toLocal8Bit().constData());
        if (!pw) return fail("there is no user " + user);
        if (pw->pw_uid == 0) return fail("user " + user + " is root's");
        manifest_ = m;
        program_.clear();
        arguments_.clear();
        error_.clear();
        attach_ = at;
        user_ = user;
        userId_ = pw->pw_uid;
        restarts_ = failures_ = backoffDelay_ = 0;
        set("none");
        emit changed();
        return true;
    }
    if (!m["exec"].isArray() || m["exec"].toArray().isEmpty()) return fail("exec must be a non-empty array");
    const auto exec = m["exec"].toArray();
    for (const auto& part : exec)
        if (!part.isString()) return fail("every exec entry must be a string");
    const QString program = exec[0].toString();
    if (QFileInfo(program).isRelative()) return fail("exec must be an absolute path: " + program);
    if (!QFileInfo(program).isExecutable()) return fail(program + " is not executable");
    if (m.contains("env") && !m["env"].isObject()) return fail("env must be an object");
    const auto extra = m["env"].toObject();
    for (auto it = extra.begin(); it != extra.end(); ++it)
        if (!it.key().startsWith("NINA_") || !it.value().isString())
            return fail("env may set NINA_* strings only, not " + it.key());
    manifest_ = m;
    program_ = program;
    error_.clear();
    arguments_.clear();
    for (int i = 1; i < exec.size(); ++i) arguments_ << exec[i].toString();
    environment_ = base;
    for (auto it = extra.begin(); it != extra.end(); ++it) environment_.insert(it.key(), it.value().toString());
    process_.setProcessEnvironment(environment_);
    restarts_ = failures_ = backoffDelay_ = 0;
    set("none");
    emit changed();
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
    if (attached()) {  // she comes by herself: listen for her
        if (server_.isListening()) return;
        stopping_ = false;
        QLocalServer::removeServer(attach_);  // a former System UI's
        server_.setSocketOptions(QLocalServer::UserAccessOption | QLocalServer::GroupAccessOption);
        if (!server_.listen(attach_)) {
            error_ = "cannot listen at " + attach_ + ": " + server_.errorString();
            qWarning("persona %s: %s", qPrintable(name()), qPrintable(error_));
        }
        return set(restarts_ ? "restarting" : "starting");
    }
    if (program_.isEmpty() || process_.state() != QProcess::NotRunning) return;
    stopping_ = false;
    // Nothing a previous process answered counts for this one.
    sent_ = killing_ = false;
    positionObserved_ = true;
    confirmed_ = failed_ = 0;
    appliedVisible_ = false;
    appliedRect_ = {};
    set(restarts_ ? "restarting" : "starting");
    readyTimeout_.start(timing_.ready);
    process_.start(program_, arguments_);
}

void PersonaComponent::stop() {
    stopping_ = true;
    for (auto* timer : {&backoff_, &readyTimeout_, &placeTimeout_, &healthy_}) timer->stop();
    if (attached()) {  // closed without bye: the System UI is gone, she waits for the next one
        if (socket_) {
            auto* s = socket_.data();
            socket_ = nullptr;
            s->disconnect(this);
            s->abort();
            s->deleteLater();
        }
        peerPid_ = 0;
        appliedVisible_ = false;
        server_.close();
        return set("none");
    }
    if (process_.state() == QProcess::NotRunning) return set(program_.isEmpty() ? state_ : "none");
    process_.closeWriteChannel();
    if (!process_.waitForFinished(1000)) {
        process_.kill();
        process_.waitForFinished(1000);
    }
}

void PersonaComponent::violation(const QString& why) {
    if (attached()) {  // not ours to kill: bye, and she ends; the supervisor starts her again
        if (!socket_ || killing_) return;
        killing_ = true;
        error_ = why;
        qWarning("persona %s: %s; bye", qPrintable(name()), qPrintable(why));
        auto bye = ("bye " + QString(why).simplified()).toUtf8().left(int(MaxLine)) + "\n";
        socket_->write(bye);
        QTimer::singleShot(1000, socket_, &QLocalSocket::abort);  // one that does not read: closed all the same
        socket_->disconnectFromServer();
        return;
    }
    if (process_.state() == QProcess::NotRunning || killing_) return;
    killing_ = true;
    error_ = why;
    qWarning("persona %s: %s; restarting it", qPrintable(name()), qPrintable(why));
    process_.kill();  // exited() restarts it
}

void PersonaComponent::exited() {
    for (auto* timer : {&readyTimeout_, &placeTimeout_, &healthy_}) timer->stop();
    confirmed_ = failed_ = 0;
    appliedVisible_ = false;
    appliedRect_ = {};
    mood_.clear();
    if (stopping_) return set("none");
    // Mandatory: always restart, with a bounded backoff (0.25 s doubling to 4 s).
    // It resets only after the component stayed ready for timing_.healthy.
    ++restarts_;
    backoffDelay_ = std::min(250 << std::min(failures_++, 4), 4000);
    set("restarting");
    emit changed();
    backoff_.start(backoffDelay_);
}

QIODevice* PersonaComponent::io() {
    if (attached()) return socket_.data();
    return &process_;
}

void PersonaComponent::accepted() {
    while (auto* c = server_.nextPendingConnection()) {
        ucred cred{};
        socklen_t size = sizeof cred;
        const bool known = ::getsockopt(int(c->socketDescriptor()), SOL_SOCKET, SO_PEERCRED, &cred, &size) == 0;
        QByteArray refused;
        if (!known) refused = "bye who you are is not known\n";
        else if (cred.uid != userId_) refused = "bye not " + user_.toUtf8() + "\n";
        if (refused.isEmpty() && stopping_) {  // hers, but the System UI is stopping: closed without a word (a bye would
            c->abort();                        // end her, and the supervisor's restarts would stop her group): she redials
            c->deleteLater();
            continue;
        }
        if (!refused.isEmpty()) {
            qWarning("persona %s: a connection refused (uid %u): %s", qPrintable(name()), known ? cred.uid : 0u,
                     refused.trimmed().constData());
            c->write(refused);
            connect(c, &QLocalSocket::disconnected, c, &QObject::deleteLater);
            QTimer::singleShot(1000, c, &QLocalSocket::abort);
            c->disconnectFromServer();
            continue;
        }
        if (socket_) {  // hers again, before her former one was seen to close: the newer wins, the older goes without a word
            auto* old = socket_.data();
            socket_ = nullptr;
            old->disconnect(this);
            old->abort();
            old->deleteLater();
            for (auto* timer : {&readyTimeout_, &placeTimeout_, &healthy_}) timer->stop();
            ++restarts_;
            qWarning("persona %s: a newer connection of hers: the former one closed", qPrintable(name()));
        }
        // Nothing a previous connection answered counts for this one.
        socket_ = c;
        peerPid_ = cred.pid;
        sent_ = killing_ = false;
        positionObserved_ = true;
        confirmed_ = failed_ = 0;
        appliedVisible_ = false;
        appliedRect_ = {};
        mood_.clear();
        error_.clear();
        connect(c, &QLocalSocket::readyRead, this, &PersonaComponent::readLines);
        connect(c, &QLocalSocket::disconnected, this, &PersonaComponent::disconnected);
        set(restarts_ ? "restarting" : "starting");
        readyTimeout_.start(timing_.ready);
        emit changed();
        readLines();  // what came with it
    }
}

void PersonaComponent::disconnected() {
    auto* c = qobject_cast<QLocalSocket*>(sender());
    if (!c || c != socket_) return;
    socket_ = nullptr;
    c->deleteLater();
    for (auto* timer : {&readyTimeout_, &placeTimeout_, &healthy_}) timer->stop();
    peerPid_ = 0;
    confirmed_ = failed_ = 0;
    appliedVisible_ = false;
    appliedRect_ = {};
    mood_.clear();
    if (stopping_) return set("none");
    ++restarts_;  // her region says she is restarting: she comes again by herself
    set("restarting");
    emit changed();
}

PersonaComponent::Placement PersonaComponent::placement() const {
    if (!ready() || !revision_ || !sent_) return Placement::Down;
    if (failed_ == revision_) return Placement::Failed;
    if (confirmed_ == revision_) return Placement::Applied;
    return Placement::Pending;
}

void PersonaComponent::readLines() {
    auto* in = io();
    if (!in || (attached() && killing_)) return;  // attached: after bye nothing she says counts
    while (in->canReadLine()) {
        const auto raw = in->readLine();
        if (raw.size() > MaxLine + 1) return violation(QString("line of %1 bytes").arg(raw.size()));
        const auto parts = QString::fromUtf8(raw).trimmed().split(' ', Qt::SkipEmptyParts);
        if ((parts.size() == 3 || parts.size() == 4) && parts[0] == Contract && parts[1] == "ready") {
            if (!launching()) return violation("ready twice");
            if (parts[2] != appId()) return violation("ready for app id " + parts[2]);
            if (parts.size() == 4 && parts[3] != "nopos") return violation("unknown ready flag " + parts[3]);
            positionObserved_ = parts.size() == 3;  // nopos: a Wayland client cannot see its own position
            readyTimeout_.stop();
            healthy_.start(timing_.healthy);
            set("ready");
            in->write("speaks 2\nspeaks 3\nspeaks 4\n");  // one of a lower contract ignores the newer lines
            // attached, her supervisor starts her, not we: she has not our IVX_POINTER, so we say it. The arrow is over
            // both windows or over neither (a bench with a mouse; the owner, 28 December 2026: on the Pi it vanished over her)
            if (attached() && qEnvironmentVariable("IVX_POINTER") == "1") in->write("pointer\n");
            sync();
            continue;
        }
        static const QStringList moods{"asleep", "awake", "hearing", "speaking", "away"}, asks{"home", "small", "settings", "hear"};
        if (parts.size() == 2 && parts[0] == "state" && ready() && moods.contains(parts[1])) {
            if (mood_ != parts[1]) {
                mood_ = parts[1];
                emit changed();
            }
            continue;
        }
        if (parts.size() == 2 && parts[0] == "ask" && ready() && asks.contains(parts[1])) {
            emit asked(parts[1]);
            continue;
        }
        if (parts.size() == 2 && parts[0] == "step" && ready() && (parts[1] == "left" || parts[1] == "right")) {
            emit stepped(parts[1]);
            continue;
        }
        static const QStringList looks{"auto", "light", "dark"};
        if (parts.size() == 2 && parts[0] == "look" && ready() && looks.contains(parts[1])) {
            emit looked(parts[1]);
            continue;
        }
        if (parts.size() == 2 && parts[0] == "daynight" && ready() && (parts[1] == "day" || parts[1] == "night")) {
            emit daynight(parts[1] == "day" ? QStringLiteral("DAY") : QStringLiteral("NIGHT"));  // VSS DayNightMode's words
            continue;
        }
        if (parts.size() != 7 || parts[0] != "applied" || !ready())
            return violation("unexpected line: " + QString::fromUtf8(raw.left(64)).trimmed());
        bool ok = false;
        const quint64 revision = parts[1].toULongLong(&ok);
        int v[4] = {};
        for (int i = 0; i < 4 && ok; ++i) {
            if (i < 2 && !positionObserved_) ok = parts[i + 2] == "-";  // nopos: "-" for x and y, nothing else
            else v[i] = parts[i + 2].toInt(&ok);
        }
        if (!ok || !revision || (parts[6] != "0" && parts[6] != "1")) return violation("malformed applied line");
        if (revision > revision_) return violation(QString("applied %1, only %2 was sent").arg(revision).arg(revision_));
        if (revision <= confirmed_ || revision == failed_) continue;  // duplicate or stale
        placeTimeout_.start(timing_.place);                         // alive: superseded replies count for that
        if (revision < revision_) continue;                         // superseded: wait for the latest
        // The latest placement: it must be what was asked. Without an observed
        // position only its size and visibility are checked; the position stays
        // the requested one (under AGL: what the System UI asked agl-shell for).
        const QRect rect = positionObserved_ ? QRect(v[0], v[1], v[2], v[3])
                                             : QRect(sentRect_.topLeft(), QSize(v[2], v[3]));
        const bool visible = parts[6] == "1";
        placeTimeout_.stop();
        appliedVisible_ = visible;
        appliedRect_ = rect;
        if (visible != sentVisible_ || (visible && rect != sentRect_)) {
            failed_ = revision;
            const auto where = positionObserved_ ? QString("%1,%2").arg(rect.x()).arg(rect.y()) : QString("-,-");
            error_ = QString("placement %1: reported %2 %3 %4x%5, asked %6 %7,%8 %9x%10").arg(revision)
                         .arg(visible ? "shown" : "hidden").arg(where).arg(rect.width()).arg(rect.height())
                         .arg(sentVisible_ ? "shown" : "hidden").arg(sentRect_.x()).arg(sentRect_.y())
                         .arg(sentRect_.width()).arg(sentRect_.height());
        } else {
            confirmed_ = revision;
        }
        emit changed();
        emit applied(revision);
    }
    if (in->bytesAvailable() > MaxLine) violation("unterminated line over 256 bytes");
}

QRect PersonaComponent::region() const {
    if (!window_ || !region_ || !window_->isVisible() || !region_->isVisible() || region_->width() <= 0) return {};
    // Not on the screen: she stays where she is when the on-screen keyboard lifts the page beside her.
    const auto scene = region_->mapRectToItem(window_->contentItem(), QRectF(0, 0, region_->width(), region_->height())).toRect();
    return scene.translated(window_->position());
}

quint64 PersonaComponent::sync() {
    if (!ready()) return 0;
    const QRect rect = region();
    const bool visible = !rect.isEmpty();
    if (sent_ && rect == sentRect_ && visible == sentVisible_) return revision_;
    sent_ = true;
    sentRect_ = rect;
    sentVisible_ = visible;
    ++revision_;
    const auto line = QString("place %1 %2 %3 %4 %5 %6\n").arg(revision_).arg(rect.x()).arg(rect.y())
                          .arg(rect.width()).arg(rect.height()).arg(visible ? 1 : 0);
    auto* out = io();
    if (!out || out->write(line.toUtf8()) < 0) violation("cannot write place: " + (out ? out->errorString() : QString("no connection")));
    else if (out->bytesToWrite() > MaxBacklog) violation("not reading its input");
    else if (!placeTimeout_.isActive()) placeTimeout_.start(confirmed_ || failed_ ? timing_.place : timing_.ready);  // the first: her window is still being made
    emit changed();
    return revision_;
}

}  // namespace ivx::ui
