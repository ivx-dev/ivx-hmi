#pragma once

// The car's marketplace (README.md): what the ground station's depot offers this car, and what a person has done with a plugin of it. As root.
#include "Plugin.h"
#include "SignedListing.h"
#include "Station.h"
#include <QVersionNumber>
#include <map>

namespace ivx {

struct MarketPlaces {
    QString config = "/etc/ivx/marketplace.json", state = "/var/lib/ivx/market", plugins = ImagePlugins, platform = DeviceFile,
            services = "/etc/ivx/services.d", interface = "/usr/share/ivx/INTERFACE", kept = "/var/lib/ivx-plugin-state",
            bundle = "/usr/share/mender/modules/v3/ivx-bundle", parked = "theia-state", station = Station::Helper, scheme = "https";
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

private:
    struct Offer {
        QJsonObject asset;  // as the depot says it (Station.h)
        QVersionNumber version;
        QString why;  // it is not for this car; empty: it is
    };
    class Work;  // one request: alone, and written down

    bool depot() const;  // the station's depot has answered this car once; until then the signed listing counts
    SignedListing listing() const { return {places_.config, file("listing.json"), places_.scheme}; }
    QList<QJsonObject> assets() const;
    std::map<QString, Offer> offers() const;
    void takeOut(const QList<QJsonObject>& assets) const;
    PluginManifest installed(const QString& name) const;  // no name: it is not
    QString bundle(const QStringList& words, QByteArray* out = nullptr) const;  // why not; empty: done
    bool parked() const;
    void drop(const QString& name) const;
    QString file(const char* name) const { return places_.state + "/" + name; }

    MarketPlaces places_;
    Station station_{places_.station};
};

}  // namespace ivx
