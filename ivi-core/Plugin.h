#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <map>

namespace ivx {

// An installed plugin with a view (IVX-HMI §19): Nina's plugin.yaml, read by
// Core. One directory per plugin: <root>/<name>/plugin.yaml and
// <root>/<name>/view/<machine>/<library>.

// What the platform says about a system part, one file per service:
// <services.d>/<name>.yaml with name, unit, socket and audio: {role}.
struct Service {
    QString unit, socket, role;  // role empty: it makes no sound
};

// What this device offers. A plugin's `needs` and `system.services` are checked
// against it at discovery and again at each activation.
struct Platform {
    QStringList facilities;  // "ivx-view/1", ...
    std::map<QString, Service> services;
    QStringList refused;  // table files not used, with the reason
};
Platform readPlatform(const QString& servicesDir, const QStringList& facilities);

struct PluginManifest {
    QString name;
    QString library;  // absolute, inside the plugin's directory
    QString qml;      // the module in the library's resources
    QStringList needs;
    QStringList routes;  // the /ui routes the view may call
    std::map<QString, QString> services;  // name -> the role asked for, or empty
    int callMs = 2000;
    QJsonObject ui;  // the System UI descriptor, as a feature's ui.json
};

struct PluginRead {
    enum Outcome { Loaded, Skipped, Refused };
    Outcome outcome = Refused;
    QString reason;  // of a skip or a refusal
    PluginManifest manifest;
};
PluginRead readPlugin(const QString& directory);

// Why this device cannot run the plugin, naming the missing part; empty: it can.
QString unmet(const PluginManifest& plugin, const Platform& platform);

}  // namespace ivx

// A view library is a Qt plugin with this IID and the metadata {"plugin": NAME}.
// The IID is the version of what the host gives its QML (PluginModel.h).
#define IVX_VIEW_IID "org.ivx.hmi.View/1"
