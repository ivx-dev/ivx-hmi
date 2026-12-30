#pragma once

// The marketplace before the depot (README.md, "The change-over"): a listing signed by the release key, at a public address. For a car whose
// ground station has no depot yet. When every station has one, this file and SignedListing.cpp go, with what Market.cpp and Fetch.h have for them.
#include "Fetch.h"
#include <QJsonObject>
#include <QList>
#include <functional>

namespace ivx {

class SignedListing {
public:
    // `config`: /etc/ivx/marketplace.json; `kept`: where the listing that was taken lies.
    SignedListing(const QString& config, QString kept, QString scheme);

    bool there() const { return !server_.isEmpty(); }  // the car names one
    bool valid() const;                                // the one that it has, today
    qint64 number() const { return listing_["number"].toInteger(); }
    QList<QJsonObject> assets() const;                 // as the depot says them (Station.h), each with its `url`
    // `bundle`: ivx-bundle's words, which say whose the listing is; `work`: a folder for the file as it comes. What to say to the person.
    QString take(const QString& work, const std::function<QString(const QStringList&, QByteArray*)>& bundle);
    void load(const QJsonObject& asset, QFile& to) const;

private:
    const QString kept_, scheme_;
    QString server_, ca_;
    QStringList hosts_;
    QJsonObject listing_;  // empty: none
};

// Whole or not at all, and on the disk.
void write(const QString& path, const QByteArray& text);
QJsonObject object(const QString& path);

}  // namespace ivx
