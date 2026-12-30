#pragma once

// A file from the network, for the installer (plugin-tool) and the marketplace.
#include <QByteArray>
#include <QFile>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <stdexcept>

namespace ivx {

// What is asked is not done; the text is the reason, for a person.
struct Refused : std::runtime_error {
    explicit Refused(const QString& why) : std::runtime_error(why.toStdString()) {}
};

// At most `limit` bytes of `url` into `out`; its SHA-256. `ca`: a file with whom it trusts beside the system's.
// Without `hosts` it follows no redirect. With them it follows one, to https:// and one of those hosts, and no second (market/README.md).
QByteArray fetch(const QUrl& url, qint64 limit, QIODevice& out, const QString& ca = {}, const QStringList& hosts = {});

// Goes on with `out` from its end, to `size` bytes and no further, by a link that nobody is told of. It follows no redirect. `ca`: certificates (PEM),
// and then these alone count. It returns when all has come, and also when it broke off: how much there is says `out`.
void more(const QUrl& link, const QByteArray& ca, qint64 size, QFile& out);

}  // namespace ivx
