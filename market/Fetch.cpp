#include "Fetch.h"
#include <QCryptographicHash>
#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSslConfiguration>
#include <memory>

namespace ivx {

// What arrives is hashed on its way.
QByteArray fetch(const QUrl& url, qint64 limit, QIODevice& out, const QString& ca) {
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
    QCryptographicHash hash(QCryptographicHash::Sha256);
    qint64 size = 0;
    QString problem;
    const auto take = [&] {
        const auto part = reply->readAll();
        if (!problem.isEmpty() || part.isEmpty()) return;
        size += part.size();
        if (size > limit) problem = "is larger than the listing says";
        else if (out.write(part) != part.size()) problem = "cannot be written: " + out.errorString();
        hash.addData(part);
        if (!problem.isEmpty()) reply->abort();
    };
    QEventLoop loop;
    QObject::connect(reply.get(), &QNetworkReply::readyRead, &loop, take);
    QObject::connect(reply.get(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
    if (!reply->isFinished()) loop.exec();
    const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    if (reply->error() == QNetworkReply::NoError) take();
    if (problem.isEmpty() && reply->error() != QNetworkReply::NoError) problem = "did not arrive: " + reply->errorString();
    if (problem.isEmpty() && status.isValid() && status.toInt() != 200)
        problem = "did not arrive: HTTP " + status.toString();
    if (!problem.isEmpty()) throw Refused(url.fileName() + " " + problem);
    return hash.result().toHex();
}

}  // namespace ivx
