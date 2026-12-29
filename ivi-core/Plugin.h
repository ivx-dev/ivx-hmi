#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <map>

namespace ivx {

// An installed plugin with a view (IVX-HMI §19): Nina's plugin.yaml, read by
// Core. One directory per plugin: <root>/<name>/plugin.yaml and
// <root>/<name>/view/<machine>/<version>/<library>.

// What the platform says about a system part, one file per service:
// <services.d>/<name>.yaml with name, unit or user, socket and audio: {role} or {roles: [..]}.
// Several roles: the part's streams are told apart by their media.role (audiod/README.md).
struct Service {
    QString unit, socket;  // unit: of systemd; or "user:NAME", a child of Theia's supervisor with that user (GROUP or GROUP.PART)
    QStringList roles;  // none: it makes no sound
    // No socket: Nina's voice, what our pages play, or a part a node plugin asks for by the audio service's node port.
};
constexpr auto Assistant = "Assistant";  // the role of Nina's own voice: no plugin may ask for it
constexpr auto Pages = "ivx-system-ui.service";  // whose processes play what a plugin's page plays (ivi-core/web)

// What this device offers. A plugin's `needs` and `system.services` are checked
// against it at discovery and again at each activation.
struct Platform {
    QStringList facilities;  // "ivx-view/1", ...
    std::map<QString, Service> services;
    QStringList refused;  // table files not used, with the reason
    QStringList off;      // the plugins that a person switched off (readSwitchedOff)
};
Platform readPlatform(const QString& servicesDir, const QStringList& facilities);
// The updater's word (meta-ivx-emu, ivx-bundle: it alone writes the file), a name on each line. No file: none is off; a line that
// is no plugin's name says nothing.
constexpr auto SwitchedOff = "/var/lib/ivx/switched-off";
QStringList readSwitchedOff(const QString& file);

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
    QString avatar;  // the file of its small picture; empty: it has none, or none that is as it should be
    bool preinstalled = false, removable = true;  // the first bundle has it; a person may remove it (README, the marketplace)
    uint32_t id = 0;  // of its node: the instance of its address (ivx manifests/addresses.yaml); 0: it has none
    QString web;        // the folder web/ of its page (WebPages.h); which of `ui.presentations` are the page: `web`. Empty: all are QML
    bool served = false;  // `served_by: nina`: the node is in her process, and the plugin has none
    bool own = false;     // `served_by: ivi-core`: the node is IVI Core's, and the plugin has files for Nina only (plugins/screen)
    QString persona;     // `kind: persona`: whom it lets stand in for Nina. Files only; Nina reads them, Core shows nothing
    bool rules = false;  // it brings rules for Nina (`skill`)
    QString library;  // absolute, inside the plugin's directory
    bool restart = false;  // `view.restart`: a library of its view stays in the process, so another version waits for the System UI's next start
    QString qml;      // the module in the library's resources; empty: all of its panels are the page
    QStringList needs;
    std::map<QString, QStringList> services;  // name -> the roles asked for, or none
    QStringList folders;  // `run`, `state`: its own, made by the image (plugins/common/Kept.h)
    int memoryMb = 64;    // of real memory, for its process. Declared: the image sets the limit
    QStringList hosts;    // whom it calls in the network, "*.NAME": all under it. A page reaches these alone; of a process: not yet enforced
    QJsonArray settings;  // {key, label, unit}: what a person can set, in the order to show it. The rest is in its model
    QJsonObject ui;  // the System UI descriptor, as a feature's ui.json
};

struct PluginRead {
    enum Outcome { Loaded, Skipped, Refused };
    Outcome outcome = Refused;
    QString reason;  // of a skip or a refusal
    PluginManifest manifest;
};
PluginRead readPlugin(const QString& directory, const QString& machine = {});  // whose view; empty: this machine's

// How a plugin's view stands in the pane and in the middle, by the module's own files (FOLDER, as it is in the library's resources).
struct ViewForm {
    bool faces = false;  // Simple.qml and Full.qml, exchanged by the pane's step; else Panel.qml and Pane.qml, and the plugin decides
    QString problem;     // both forms: nobody can say which is meant
};
ViewForm viewForm(const QString& folder, const QString& module = {});
// Where a version's QML is among the process's resources, without the colon or qrc: before it.
QString viewFolder(const PluginManifest& plugin);

// A plugin's small picture (`avatar: avatar.webp`): a still WebP of 128 x 128, of at most 16 KiB.
bool isAvatar(const QByteArray& bytes);

// The keys under a plugin.yaml's `system` that this IVI Core reads (Plugin.cpp).
QStringList systemKeys();

// Why this device cannot run the plugin, naming the missing part; empty: it can.
QString unmet(const PluginManifest& plugin, const Platform& platform);

}  // namespace ivx
