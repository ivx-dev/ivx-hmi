#pragma once

// The plugins on this device: the image's and the installed ones.
#include <functional>
#include "Listing.h"
#include "Plugin.h"
#include <map>

namespace ivx {

struct Places {
    QString platform = DeviceFile, image = ImagePlugins, installed = InstalledPlugins, services = "/etc/ivx/services.d",
            state = "/var/lib/ivx-plugin-state";
};

class Store {
public:
    // The record of what was installed, in the plugin's own folder: the listed
    // version's fields, the files of this machine, and where they came from.
    static constexpr auto Record = "installed.json";

    explicit Store(Places places);

    const Device& device() const { return device_; }
    QStringList carried() const { return names(places_.image); }
    QStringList installed() const { return names(places_.installed); }
    // The installed plugin's record; throws where there is none.
    Listed record(const QString& name) const;

    // Why this version cannot be installed here; empty: it can, as far as the listing tells.
    QString unfit(const Listed& plugin) const;
    // `name` and what it brings, all fetched and checked before the first is put in
    // place, and those it brings first. Returns what was put in place.
    QStringList install(const Listing& listing, const QString& name, const QString& version, const QString& from);
    void remove(const QString& name);
    // An image's own plugins, where the image is built: what IVI Core would leave out or Nina not read. `note` is told of
    // a plugin that this image has no part for: that is no fault. Returns what is wrong.
    static QStringList check(const QString& tree, const std::function<void(const QString&, const QString&)>& note);
    // Every file against the record. Returns what is wrong.
    QStringList verify(const QString& name) const;

private:
    static QStringList names(const QString& root);
    QString staging(const QString& name = {}) const { return places_.installed + "/.new" + (name.isEmpty() ? "" : "/" + name); }
    QString home(const QString& name) const { return places_.installed + "/" + name; }
    void sameListing(const QString& name, const QString& from) const;
    void begin();  // allowed here, alone at it, and nothing left of an earlier run
    void collect(const Listing& listing, const QString& name, const QString& version, QStringList& path, QList<Listed>& out) const;
    void stage(const Listing& listing, const Listed& plugin, const QString& from) const;
    void place(const QString& name) const;

    Places places_;
    Device device_;
    Platform platform_;
    int lock_ = -1;
};

}  // namespace ivx
