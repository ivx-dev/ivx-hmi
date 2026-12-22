#pragma once

#include "HostModel.h"
#include <QElapsedTimer>
#include <QJSValue>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>
#include <optional>

namespace ivx {

// The `model` of a plugin's view (org.ivx.hmi.View/1): the link to its plugin
// host, HTTP/1.1 on a unix socket. The QML never gets the socket.
//
//   state      the module's last /ui/state document, read or told. Kept while the host
//              is away, when `available` is false: what is shown may be old.
//   link       connecting (no state yet), up, or away (the reconnection is running)
//   get, post  one of the manifest's view.ui routes. False: not sent (no such
//              route, link not up, body over 64 KiB, 8 calls under way). Otherwise
//              answer(status, body) is called once, with status 0 if none came.
//
// An event is {"kind", "data"}: data is a whole state, or kind is plugin_restarted.
// Every state carries {start, revision}. Order: open GET /ui/events, read
// GET /ui/state, then apply each event one above. A gap, another start, a restart
// or a reconnection reads the state again. A call is never repeated, and its answer
// does not set `state`: the event of the change does.
class PluginModel final : public HostModel {
    Q_OBJECT
    Q_PROPERTY(QString link READ link NOTIFY changed FINAL)
    Q_PROPERTY(QJsonObject state READ state NOTIFY changed FINAL)

public:
    PluginModel(const QString& socket, const QStringList& routes, int callMs);

    void open();
    bool available() const override { return !revoked_ && link_ == "up"; }
    QString link() const { return link_; }
    QJsonObject state() const { return state_; }
    void revoke() override;

    Q_INVOKABLE bool get(const QString& route, const QJSValue& answer = {});
    Q_INVOKABLE bool post(const QString& route, const QVariantMap& body = {}, const QJSValue& answer = {});

protected:
    void halt() override;

private:
    static constexpr qsizetype MaxBody = 65536;
    static constexpr int Handshake = 3000, FirstRetry = 250, LastRetry = 5000, Settled = 10000;

    QNetworkRequest request(const QString& route) const;
    bool call(QNetworkReply* reply, const QJSValue& answer);
    bool callable(const QString& route) const;
    void readEvents();
    void event(const QByteArray& data);
    void snapshot();
    void take(const QJsonObject& state);
    void lost();
    void drop(QPointer<QNetworkReply>& reply);

    const QString socket_;
    const QStringList routes_;
    const int callMs_;
    QNetworkAccessManager network_;
    QPointer<QNetworkReply> events_, reading_;
    QByteArray line_, data_;  // of the event being received
    QTimer handshake_, retry_;
    int backoff_ = FirstRetry;
    QElapsedTimer up_;
    int calls_ = 0;
    QString link_ = "connecting";
    QJsonObject state_;
    std::optional<QJsonObject> passed_;  // the newest event seen while reading the state
};

}  // namespace ivx
