#pragma once

// The car's marketplace (README.md): the signed listing, and what a person has done with a plugin of it. As root.
#include "Fetch.h"
#include "Plugin.h"
#include <QDate>
#include <QVersionNumber>

namespace ivx {

struct MarketPlaces {
    QString config = "/etc/ivx/marketplace.json", state = "/var/lib/ivx/market", plugins = ImagePlugins, platform = DeviceFile,
            services = "/etc/ivx/services.d", interface = "/usr/share/ivx/INTERFACE", kept = "/var/lib/ivx-plugin-state",
            bundle = "/usr/share/mender/modules/v3/ivx-bundle", parked = "theia-state", scheme = "https";
};

class Market {
public:
    explicit Market(MarketPlaces places) : places_(std::move(places)) {}

    // What is offered, what is at work and what came of the last request, for the Settings page. Asks no network.
    QJsonObject now() const;
    // Each returns what to say to the person, or throws Refused. One at a time.
    QString refresh();
    QString install(const QString& name);
    QString remove(const QString& name);
    QString turn(const QString& name, bool on);  // it stays installed; off: no view, no process, no tool of Nina's
#ifdef IVX_MARKET_DEV_SOURCE
    // The development door (README.md): a second marketplace's address, kept; empty: none any more.
    QString source(const QString& server);
#endif

private:
    struct Offer {
        QVersionNumber version;
        QString file;
        QUrl url;  // schema 3: where it is; empty: beside the listing, on its server
        qint64 size = 0;
        QByteArray sha256;
        QString why;  // no version fits: the reason for the newest
    };
    struct Listed {  // a listing that the car has
        QJsonObject listing;
        QString server;       // where its packages lie, beside it
        bool second = false;  // the development door's
    };
    struct Choice {  // of a plugin, the newest version that fits of all the listings
        Offer offer;
        QJsonObject entry;
        Listed from;
        bool listed = false, current = false;  // in a listing; in one that is valid
    };
    class Work;  // one request: alone, and written down

    QJsonObject listing(const char* name = "listing.json") const;  // the one that the car has; empty: none
    QList<Listed> listings() const;                                 // the car's own marketplace's first
    QString door() const;                                           // the second marketplace's address; empty: none
    QJsonObject take(const QString& server, const char* kept, const QString& whose, const QString& ca) const;
    Offer offer(const QJsonObject& entry, bool urls) const;
    Choice choose(const QString& name, bool current) const;
    PluginManifest installed(const QString& name) const;  // no name: it is not
    QString bundle(const QStringList& words, QByteArray* out = nullptr) const;  // why not; empty: done
    bool parked() const;
    void drop(const QString& name) const;
    QString file(const char* name) const { return places_.state + "/" + name; }

    MarketPlaces places_;
};

}  // namespace ivx
