#pragma once

// A listing of plugins (marketplace.json, schema 1), and where its files come from.
#include <QByteArray>
#include <QIODevice>
#include <QJsonObject>
#include <QStringList>
#include <QUrl>
#include <stdexcept>

namespace ivx {

// A request this tool does not carry out; the text is the reason.
struct Refused : std::runtime_error {
    explicit Refused(const QString& why) : std::runtime_error(why.toStdString()) {}
};

struct ListedFile {
    QString path;  // relative, plain names only
    qint64 size = 0;
    QByteArray sha256;
};

struct Listed {
    QString name, version, withdrawn;
    bool carried = false;  // the image's own: listed for its version, without files
    bool preinstalled = false, removable = true;  // as its plugin.yaml says
    bool sources = false;  // listed by its repository and commit alone: an image's build makes it
    QStringList targets, needs, services, brings;
    QStringList views;  // "<machine> <Qt version>"
    QList<ListedFile> files;
};

// An entry's version as listed; throws Refused. Keys this tool does not know are
// ignored (the repository's own check is the strict one).
Listed readListed(const QJsonObject& entry, const QJsonObject& version);

class Listing {
public:
    // `base`: the address of the listing's folder at one commit.
    explicit Listing(QUrl base);
    // The newest version that is not withdrawn, or the one asked for.
    Listed find(const QString& name, const QString& version = {}) const;
    QStringList names() const;
    // One listed file into `out`; throws unless size and SHA-256 are the listed ones.
    void fetch(const Listed& plugin, const ListedFile& file, QIODevice& out) const;

private:
    QUrl base_;
    QJsonObject entries_;  // by name
};

}  // namespace ivx
