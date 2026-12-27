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

struct Answer {
    int status = 0;  // none: a file
    QUrl moved;      // where a redirect sends it; empty: it does not
};

// One request, which follows nothing. What a 200 (or a file) brings goes into `out` and is hashed on its way; what another answer
// brings goes nowhere, and counts towards `limit` all the same. `name` is the file's, for a person.
Answer once(const QUrl& url, qint64 limit, QIODevice& out, const QString& ca, QCryptographicHash& hash, const QString& name) {
    QNetworkAccessManager network;
    QNetworkRequest request(url);
    request.setTransferTimeout(15000);  // of silence
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    if (!ca.isEmpty()) {
        auto ssl = QSslConfiguration::defaultConfiguration();
        if (!ssl.addCaCertificates(ca)) throw Refused(ca + " has no certificate");
        request.setSslConfiguration(ssl);
    }
    const std::unique_ptr<QNetworkReply> reply(network.get(request));
    const auto kept = [&] {
        const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
        return !status.isValid() || status.toInt() == 200;
    };
    qint64 size = 0;
    QString problem;
    const auto take = [&] {
        const auto part = reply->readAll();
        if (!problem.isEmpty() || part.isEmpty()) return;
        size += part.size();
        if (size > limit) problem = "is larger than the listing says";
        else if (kept() && out.write(part) != part.size()) problem = "cannot be written: " + out.errorString();
        if (kept()) hash.addData(part);
        if (!problem.isEmpty()) reply->abort();
    };
    QEventLoop loop;
    QObject::connect(reply.get(), &QNetworkReply::readyRead, &loop, take);
    QObject::connect(reply.get(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
    if (!reply->isFinished()) loop.exec();
    const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    if (reply->error() == QNetworkReply::NoError) take();
    if (problem.isEmpty() && reply->error() != QNetworkReply::NoError) problem = "did not arrive: " + reply->errorString();
    if (problem.isEmpty() && moving(status.toInt()) && reply->hasRawHeader("Location"))
        return {status.toInt(), url.resolved(QUrl::fromEncoded(reply->rawHeader("Location")))};
    if (problem.isEmpty() && status.isValid() && status.toInt() != 200)
        problem = "did not arrive: HTTP " + status.toString();
    if (!problem.isEmpty()) throw Refused(name + " " + problem);
    return {status.toInt(), {}};
}

}  // namespace

// GitHub answers a release asset's address with a redirect to its own store, whose name has changed before: so the hosts are
// given, by the signed listing or the car's own file, and never written here.
QByteArray fetch(const QUrl& url, qint64 limit, QIODevice& out, const QString& ca, const QStringList& hosts) {
    QCryptographicHash hash(QCryptographicHash::Sha256);
    const auto name = url.fileName();
    auto answer = once(url, limit, out, ca, hash, name);
    if (!answer.moved.isEmpty()) {
        const auto to = answer.moved;
        if (hosts.isEmpty()) throw Refused(name + " did not arrive: HTTP " + QString::number(answer.status));
        if (to.scheme() != "https") throw Refused(name + " is sent elsewhere, and not by https://");
        if (to.host().isEmpty() || !hosts.contains(to.host(), Qt::CaseInsensitive))
            throw Refused(name + " is sent to " + to.host() + ", which the marketplace does not name");
        answer = once(to, limit, out, ca, hash, name);
        if (!answer.moved.isEmpty()) throw Refused(name + " is sent on a second time");
    }
    return hash.result().toHex();
}

}  // namespace ivx
