#include "Fetch.h"
#include <QCryptographicHash>
#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSslConfiguration>
#include <memory>

namespace ivx {
namespace {

bool moving(int status) { return status == 301 || status == 302 || status == 303 || status == 307 || status == 308; }

struct Broke : Refused { using Refused::Refused; };  // it did not arrive

struct Answer {
    int status = 0;  // none: a file
    QUrl moved;      // where a redirect sends it; empty: it does not
};

QNetworkRequest asks(const QUrl& url, const QSslConfiguration& ssl) {
    QNetworkRequest request(url);
    request.setTransferTimeout(15000);  // of silence
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setSslConfiguration(ssl);
    return request;
}

// One request, which follows nothing. What a 200 (of a part: 206; or a file) brings goes into `out` and is hashed on its way; what another
// answer brings goes nowhere, and counts towards `limit` all the same. `name` is the file's, for a person.
Answer once(const QNetworkRequest& request, qint64 limit, QIODevice& out, QCryptographicHash& hash, const QString& name) {
    QNetworkAccessManager network;
    const int good = request.hasRawHeader("Range") ? 206 : 200;
    const std::unique_ptr<QNetworkReply> reply(network.get(request));
    const auto kept = [&] {
        const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
        return !status.isValid() || status.toInt() == good;
    };
    qint64 size = 0;
    QString problem;
    const auto take = [&] {
        const auto part = reply->readAll();
        if (!problem.isEmpty() || part.isEmpty()) return;
        size += part.size();
        if (size > limit) problem = "is larger than it should be";
        else if (kept() && out.write(part) != part.size()) problem = "cannot be written: " + out.errorString();
        if (kept()) hash.addData(part);
        if (!problem.isEmpty()) reply->abort();
    };
    QEventLoop loop;
    QObject::connect(reply.get(), &QNetworkReply::readyRead, &loop, take);
    QObject::connect(reply.get(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
    if (!reply->isFinished()) loop.exec();
    const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    if (reply->isOpen()) take();
    if (!problem.isEmpty()) throw Refused(name + " " + problem);
    if (reply->error() != QNetworkReply::NoError) throw Broke(name + " did not arrive: " + reply->errorString());
    if (moving(status.toInt()) && reply->hasRawHeader("Location"))
        return {status.toInt(), request.url().resolved(QUrl::fromEncoded(reply->rawHeader("Location")))};
    if (status.isValid() && status.toInt() != good) throw Broke(name + " did not arrive: HTTP " + status.toString());
    return {status.toInt(), {}};
}

}  // namespace

// GitHub answers a release asset's address with a redirect to its own store, whose name has changed before: so the hosts are
// given, by the signed listing or the car's own file, and never written here.
QByteArray fetch(const QUrl& url, qint64 limit, QIODevice& out, const QString& ca, const QStringList& hosts) {
    QCryptographicHash hash(QCryptographicHash::Sha256);
    const auto name = url.fileName();
    auto ssl = QSslConfiguration::defaultConfiguration();
    if (!ca.isEmpty() && !ssl.addCaCertificates(ca)) throw Refused(ca + " has no certificate");
    auto answer = once(asks(url, ssl), limit, out, hash, name);
    if (!answer.moved.isEmpty()) {
        const auto to = answer.moved;
        if (hosts.isEmpty()) throw Refused(name + " did not arrive: HTTP " + QString::number(answer.status));
        if (to.scheme() != "https") throw Refused(name + " is sent elsewhere, and not by https://");
        if (to.host().isEmpty() || !hosts.contains(to.host(), Qt::CaseInsensitive))
            throw Refused(name + " is sent to " + to.host() + ", which the marketplace does not name");
        answer = once(asks(to, ssl), limit, out, hash, name);
        if (!answer.moved.isEmpty()) throw Refused(name + " is sent on a second time");
    }
    return hash.result().toHex();
}

void more(const QUrl& link, const QByteArray& ca, qint64 size, QFile& out) {
    auto ssl = QSslConfiguration::defaultConfiguration();
    if (!ca.isEmpty()) ssl.setCaCertificates(QSslCertificate::fromData(ca));
    auto request = asks(link, ssl);
    request.setRawHeader("Accept-Encoding", "identity");
    if (out.size()) request.setRawHeader("Range", "bytes=" + QByteArray::number(out.size()) + "-");
    QCryptographicHash hash(QCryptographicHash::Sha256);
    try {
        once(request, size - out.size(), out, hash, "it");
    } catch (const Broke&) {  // its text has the link
    }
}

}  // namespace ivx
