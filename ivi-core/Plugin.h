#pragma once

#include <QJsonArray>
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
    QString unit, socket, role;  // role empty: it makes no sound; no socket: Nina's voice, and what our pages play
};
constexpr auto Assistant = "Assistant";  // the role of Nina's own voice: no plugin may ask for it
constexpr auto Pages = "ivx-system-ui.service";  // whose processes play what a plugin's page plays (ivi-core/web)

// What this device offers. A plugin's `needs` and `system.services` are checked
// against it at discovery and again at each activation.
struct Platform {
    QStringList facilities;  // "ivx-view/1", ...
    std::map<QString, Service> services;
    QStringList refused;  // table files not used, with the reason
};
Platform readPlatform(const QString& servicesDir, const QStringList& facilities);

// What the image says of itself (/etc/ivx/platform.yaml): its build, the machine
// and Qt a view must be built for, what it offers, and whether plugins may be
// installed on it (development images only, IVX-HMI §19.1) and from which listing.
struct Device {
    bool install = false;
    QString build, machine, qt, repo, commit;
    QStringList facilities;
    QString problem;  // the file is missing or not valid: then nothing is allowed
};
Device readDevice(const QString& file, bool ofAnyMachine = false);  // any: an image looked at where it is built
constexpr auto DeviceFile = "/etc/ivx/platform.yaml";
constexpr auto ImagePlugins = "/usr/share/ivx/plugins";
constexpr auto InstalledPlugins = "/var/lib/ivx/plugins";

// The plugins' directories, one root after the other: the image's, then the
// installed ones. A name of an earlier root is that root's, whatever is in it.
struct PluginDir {
    QString path, name;
    bool shadowed = false;  // the image has this name: not to be read
};
constexpr auto Shadowed = "the image has a plugin of this name";
QList<PluginDir> pluginDirs(const QStringList& roots);
// Both roots, the second only on an image that allows installing.
QStringList pluginRoots(const QString& image, const QString& installed, const Device& device);

struct PluginManifest {
    QString name, version, category, about;  // about: `description`
    bool preinstalled = false, removable = true;  // the first bundle has it; a person may remove it (README, the marketplace)
    uint32_t id = 0;  // of its node: the instance of its address (ivx manifests/addresses.yaml); 0: it has none
    bool node = false;  // its module is a Theia node (PluginNodes.h), not a plugin host on a socket
    QString web;        // the folder web/ of its page (WebPages.h); which of `ui.presentations` are the page: `web`. Empty: all are QML
    bool served = false;  // `served_by: nina`: the node is in her process, and the plugin has none
    bool own = false;     // `served_by: ivi-core`: the node is IVI Core's, and the plugin has files for Nina only (plugins/screen)
    QString persona;     // `kind: persona`: whom it lets stand in for Nina. Files only; Nina reads them, Core shows nothing
    bool rules = false;  // it brings rules for Nina (`skill`)
    QString library;  // absolute, inside the plugin's directory
    QString qml;      // the module in the library's resources; empty: all of its panels are the page
    QStringList needs;
    QStringList routes;  // the /ui routes the view may call
    std::map<QString, QString> services;  // name -> the role asked for, or empty
    QStringList folders;  // `run`, `state`: its own, made by the image (plugins/common/Kept.h)
    int memoryMb = 64;    // of real memory, for its process. Declared: the image sets the limit
    QStringList hosts;    // whom it calls in the network, "*.NAME": all under it. A page reaches these alone; of a process: not yet enforced
    QJsonArray settings;  // {key, label, unit}: what a person can set, in the order to show it. The rest is in its model
    int callMs = 2000;
    QJsonObject ui;  // the System UI descriptor, as a feature's ui.json
};

struct PluginRead {
    enum Outcome { Loaded, Skipped, Refused };
    Outcome outcome = Refused;
    QString reason;  // of a skip or a refusal
    PluginManifest manifest;
};
PluginRead readPlugin(const QString& directory, const QString& machine = {});  // whose view; empty: this machine's

// Why the file is not this plugin's view library; empty: it is. Read, not run. Not for
// a `node` plugin: PluginNodes::problem().
QString viewProblem(const PluginManifest& plugin);

// How a plugin's view stands in the pane and in the middle, by the module's own files (FOLDER, as it is in the library's resources).
struct ViewForm {
    bool faces = false;  // Simple.qml and Full.qml, exchanged by the pane's step; else Panel.qml and Pane.qml, and the plugin decides
    QString problem;     // both forms: nobody can say which is meant
};
ViewForm viewForm(const QString& folder);

// Why this device cannot run the plugin, naming the missing part; empty: it can.
QString unmet(const PluginManifest& plugin, const Platform& platform);

}  // namespace ivx

// A view library is a Qt plugin with this IID and the metadata {"plugin": NAME}.
// The IID is the version of what the host gives its QML (PluginModel.h).
#define IVX_VIEW_IID "org.ivx.hmi.View/1"
