#include "PluginModel.h"
#include <QJSEngine>
#include <QJsonDocument>
#include <QNetworkProxy>
#include <algorithm>

namespace ivx {
namespace {

qint64 revision(const QJsonObject& state) { return state["revision"].toInteger(-1); }
QString start(const QJsonObject& state) { return state["start"].toString(); }
bool numbered(const QJsonObject& state) { return revision(state) >= 0 && !start(state).isEmpty(); }

int status(const QNetworkReply* reply) {
    return reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
}

}  // namespace

PluginModel::PluginModel(const QString& socket, const QStringList& routes, int callMs)
    : socket_(socket), routes_(routes), callMs_(callMs) {
    network_.setProxy(QNetworkProxy::NoProxy);
    network_.setRedirectPolicy(QNetworkRequest::ManualRedirectPolicy);
    handshake_.setSingleShot(true);
    retry_.setSingleShot(true);
    connect(&handshake_, &QTimer::timeout, this, &PluginModel::lost);
    connect(&retry_, &QTimer::timeout, this, &PluginModel::open);
}

QNetworkRequest PluginModel::request(const QString& route) const {
    QNetworkRequest request(QUrl("unix+http://plugin" + route));
    request.setAttribute(QNetworkRequest::FullLocalServerNameAttribute, socket_);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    return request;
}

// ---- The link: events first, then the state.

void PluginModel::open() {
    if (revoked_) return;
    line_.clear();
    data_.clear();
    passed_.reset();
    auto wanted = request("/ui/events");
    wanted.setRawHeader("Accept", "text/event-stream");
    events_ = network_.get(wanted);
    handshake_.start(Handshake);
    connect(events_, &QNetworkReply::metaDataChanged, this, [this] {
        // Only an open stream makes the state worth reading: later changes are told.
        if (status(events_) == 200 && !reading_) snapshot();
    });
    connect(events_, &QNetworkReply::readyRead, this, &PluginModel::readEvents);
    connect(events_, &QNetworkReply::finished, this, &PluginModel::lost);
}

void PluginModel::snapshot() {
    passed_.reset();
    reading_ = network_.get(request("/ui/state"));
    handshake_.start(Handshake);
    connect(reading_, &QNetworkReply::readyRead, this, [this] {
        if (reading_->bytesAvailable() > MaxBody) lost();
    });
    connect(reading_, &QNetworkReply::finished, this, [this] {
        const auto body = reading_->error() == QNetworkReply::NoError && status(reading_) == 200
            ? QJsonDocument::fromJson(reading_->readAll()).object() : QJsonObject();
        drop(reading_);
        if (!numbered(body)) return lost();
        handshake_.stop();
        const auto passed = std::exchange(passed_, {});
        // An event told while the state was read is newer than it: read once more.
        if (passed && (start(*passed) != start(body) || revision(*passed) > revision(body))) snapshot();
        take(body);
    });
}

void PluginModel::take(const QJsonObject& state) {
    if (link_ != "up") up_.start();
    link_ = "up";
    state_ = state;
    const auto guard = dispatch();
    emit changed();
}

void PluginModel::readEvents() {
    if (status(events_) != 200) return;  // finished follows
    const QPointer<QNetworkReply> stream = events_;
    while (stream && stream == events_ && stream->bytesAvailable()) {
        line_ += stream->readLine(MaxBody + 1);
        if (line_.size() + data_.size() > MaxBody) return lost();
        if (!line_.endsWith('\n')) continue;
        const auto line = std::exchange(line_, {}).trimmed();
        if (line.startsWith("data:")) data_ += line.mid(5).trimmed() + '\n';
        else if (line.isEmpty() && !data_.isEmpty()) event(std::exchange(data_, {}));
        // Other fields say nothing Core needs; a comment keeps the line alive.
    }
}

void PluginModel::event(const QByteArray& data) {
    const auto told = QJsonDocument::fromJson(data).object();
    const auto next = told["data"].toObject();
    if (told["kind"] == "plugin_restarted") {  // another start, which tells nothing until it changes
        if (!reading_) return snapshot();
        passed_.emplace();
        return;
    }
    if (!numbered(next)) return;  // not a state
    if (reading_) {
        passed_ = next;
        return;
    }
    if (start(next) != start(state_)) return snapshot();
    if (revision(next) <= revision(state_)) return;
    if (revision(next) > revision(state_) + 1) return snapshot();
    take(next);
}

// The host is gone, silent or not speaking the contract. The last state stays.
void PluginModel::lost() {
    if (revoked_) return;
    handshake_.stop();
    drop(events_);
    drop(reading_);
    // Qt keeps six connections for a host, and one that failed is not used again:
    // the next try starts with none. Not while a call waits for its answer on one.
    if (!calls_) network_.clearConnectionCache();
    if (link_ == "up" && up_.hasExpired(Settled)) backoff_ = FirstRetry;
    retry_.start(backoff_);
    backoff_ = std::min(backoff_ * 2, LastRetry);
    if (link_ == "away") return;
    link_ = "away";
    const auto guard = dispatch();
    emit changed();
}

void PluginModel::drop(QPointer<QNetworkReply>& reply) {
    if (!reply) return;
    auto* old = reply.data();
    reply.clear();
    old->disconnect(this);
    old->abort();
    old->deleteLater();
}

// ---- Calls.

bool PluginModel::callable(const QString& route) const {
    return available() && calls_ < 8 && routes_.contains(route);
}

bool PluginModel::get(const QString& route, const QJSValue& answer) {
    return callable(route) && call(network_.get(request(route)), answer);
}

bool PluginModel::post(const QString& route, const QVariantMap& body, const QJSValue& answer) {
    const auto text = QJsonDocument(QJsonObject::fromVariantMap(body)).toJson(QJsonDocument::Compact);
    if (!callable(route) || text.size() > MaxBody) return false;
    auto wanted = request(route);
    wanted.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    return call(network_.post(wanted, text), answer);
}

bool PluginModel::call(QNetworkReply* reply, const QJSValue& answer) {
    ++calls_;
    // The host bounds the module's call; this bounds the host. Not a transfer
    // timeout: that one starts again with every byte.
    QTimer::singleShot(callMs_ + 500, reply, &QNetworkReply::abort);
    connect(reply, &QNetworkReply::readyRead, this, [reply] {
        if (reply->bytesAvailable() > MaxBody) reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, answer] {
        --calls_;
        reply->deleteLater();
        const auto body = reply->bytesAvailable() > MaxBody ? QByteArray() : reply->readAll();
        const auto document = QJsonDocument::fromJson(body);
        const bool came = document.isObject() && reply->error() != QNetworkReply::OperationCanceledError &&
                          reply->error() != QNetworkReply::RemoteHostClosedError;
        if (revoked_ || !answer.isCallable()) return;
        const auto guard = dispatch();
        auto* engine = qjsEngine(this);
        QJSValue object = engine ? engine->toScriptValue(document.object()) : QJSValue();
        answer.call({came ? status(reply) : 0, came ? object : QJSValue()});
    });
    return true;
}

// ---- End.

void PluginModel::halt() {
    handshake_.stop();
    retry_.stop();
    for (auto* reply : network_.findChildren<QNetworkReply*>()) {
        reply->disconnect(this);  // and the answer's function with it
        reply->abort();
    }
}

void PluginModel::revoke() {
    revoked_ = true;
    halt();
}

}  // namespace ivx
