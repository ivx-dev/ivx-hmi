#pragma once

// A file from the network, for the installer (plugin-tool) and the marketplace.
#include <QByteArray>
#include <QIODevice>
#include <QString>
#include <QUrl>
#include <stdexcept>

namespace ivx {

// What is asked is not done; the text is the reason, for a person.
struct Refused : std::runtime_error {
    explicit Refused(const QString& why) : std::runtime_error(why.toStdString()) {}
};

// At most `limit` bytes of `url` into `out`; its SHA-256. Follows no redirect. `ca`: a file with whom it trusts beside the system's.
QByteArray fetch(const QUrl& url, qint64 limit, QIODevice& out, const QString& ca = {});

}  // namespace ivx
