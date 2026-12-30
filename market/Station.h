#pragma once

// The car's ground station, asked by the one helper that has the car's own token (meta-ivx-emu, ivx-update/station): what its depot offers
// this car, and links to load it (perotheia/theia-depot, docs/depot.md). Its answer is no proof of anything: whose a file is and what it is
// says its signature, which others check. Nothing of an answer that is not as it must be is taken, and no word of one is a path.
#include "Fetch.h"
#include <QJsonObject>
#include <QList>

namespace ivx {

struct NoDepot : Refused { using Refused::Refused; };     // this station has none (yet)
struct NotOffered : Refused { using Refused::Refused; };  // the file is not to be had, by this car

class Station {
public:
    static constexpr auto Silent = "the ground station doesn't answer";
    static constexpr auto Helper = "/usr/libexec/ivx-update/station";
    explicit Station(QString helper = Helper) : helper_(std::move(helper)) {}

    bool there() const;  // the helper is
    // What it says of this kind, those to be taken out too: each with a name, a version, a machine and a signed file. `about` is as it came.
    QList<QJsonObject> assets(const QString& kind) const;
    static bool offered(const QJsonObject& asset);
    // For one file of an asset, for ten minutes. `ca`: certificates (PEM), and then those alone count for it. Never in a log or an answer to a person.
    struct Link {
        QUrl url;
        QByteArray ca;
    };
    Link link(const QString& kind, const QString& name, const QString& version, const QString& machine, const QString& file) const;
    // The signed file of an asset into `to`, going on after a break. More bytes than were said are refused; whether it is the file, sees the caller.
    void load(const QJsonObject& asset, QFile& to) const;

private:
    QByteArray ask(const QString& what, int status) const;  // what follows the answer's first line; another status than this one: Refused
    QString helper_;
};

}  // namespace ivx
