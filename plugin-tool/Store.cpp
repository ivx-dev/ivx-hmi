#include "Store.h"
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <QStorageInfo>
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <map>
#include <sys/file.h>
#include <unistd.h>

namespace ivx {
namespace {

// To the disk, a file or a folder: a rename must never be there before its content.
void flush(const QString& path) {
    const int fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_CLOEXEC);
    const bool done = fd >= 0 && ::fsync(fd) == 0;
    const int error = errno;
    if (fd >= 0) ::close(fd);
    if (!done) throw Refused(path + " cannot be written to the disk: " + std::strerror(error));
}

void rename(const QString& from, const QString& to, unsigned flags) {
    if (::renameat2(AT_FDCWD, QFile::encodeName(from).constData(), AT_FDCWD, QFile::encodeName(to).constData(), flags) != 0)
        throw Refused(to + " cannot be put in place: " + std::strerror(errno));
}

void clear(const QString& dir) {
    if (!QDir(dir).removeRecursively()) throw Refused(dir + " cannot be removed");
}

// Everything below `dir` that is no folder, links and hidden names with it.
QStringList below(const QString& dir) {
    QStringList out;
    QDirIterator it(dir, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const auto info = it.nextFileInfo();
        if (info.isSymLink() || !info.isDir()) out.append(QDir(dir).relativeFilePath(info.absoluteFilePath()));
    }
    return out;
}

QJsonObject json(const Listed& p, const QString& from) {
    QJsonArray files, views;
    for (const auto& f : p.files)
        files.append(QJsonObject{{"path", f.path}, {"size", f.size}, {"sha256", QString::fromLatin1(f.sha256)}});
    for (const auto& view : p.views)
        views.append(QJsonObject{{"machine", view.section(' ', 0, 0)}, {"qt", view.section(' ', 1)}});
    return {{"name", p.name}, {"version", p.version}, {"from", from},
            {"preinstalled", p.preinstalled}, {"removable", p.removable},
            {"targets", QJsonArray::fromStringList(p.targets)}, {"needs", QJsonArray::fromStringList(p.needs)},
            {"services", QJsonArray::fromStringList(p.services)}, {"brings", QJsonArray::fromStringList(p.brings)},
            {"views", views}, {"files", files}};
}

}  // namespace

Store::Store(Places places) : places_(std::move(places)), device_(readDevice(places_.platform)),
                              platform_(readPlatform(places_.services, device_.facilities)) {}

QStringList Store::names(const QString& root) {
    QStringList out;
    for (const auto& dir : pluginDirs({root})) out.append(dir.name);
    return out;
}

Listed Store::record(const QString& name) const {
    QFile file(home(name) + "/" + Record);
    if (!file.open(QIODevice::ReadOnly)) throw Refused(name + " has no record of its installation");
    const auto root = QJsonDocument::fromJson(file.readAll()).object();
    const auto out = readListed(root, root);
    if (out.name != name) throw Refused(name + " has the record of " + out.name);
    return out;
}

QString Store::unfit(const Listed& p) const {
    if (carried().contains(p.name)) return "the image has a plugin of this name";
    if (p.sources) return "it comes with the image: the listing has its sources only";
    if (p.carried) return "it comes with an image, and this one does not have it";
    if (!p.targets.contains("ivx")) return "it is not for ivx";
    for (const auto& need : p.needs)
        if (!device_.facilities.contains(need)) return "it needs " + need + ", which this device does not offer";
    for (const auto& service : p.services)
        if (!platform_.services.count(service)) return "it needs the system part " + service + ", which is not on this device";
    if (!p.views.isEmpty() && !p.views.contains(device_.machine + " " + device_.qt))
        return "it has no view for " + device_.machine + " with Qt " + device_.qt;
    return {};
}

void Store::begin() {
    if (!device_.problem.isEmpty()) throw Refused("nothing is installed on this image: " + device_.problem);
    if (!device_.install) throw Refused("nothing is installed on this image: its platform.yaml does not allow it");
    if (!QDir().mkpath(places_.installed)) throw Refused(places_.installed + " cannot be made");
    lock_ = ::open(QFile::encodeName(places_.installed + "/.lock").constData(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (lock_ < 0) throw Refused(places_.installed + " cannot be written: " + std::strerror(errno));
    if (::flock(lock_, LOCK_EX | LOCK_NB) != 0) throw Refused("another ivx-plugin is at work");
    clear(staging());
}

// What Nina reads of a plugin is all there, or there is none of it. What it says is hers to judge.
static QString ninaProblem(const QString& nina) {
    if (!QFileInfo::exists(nina)) return {};
    QStringList parts{"messages.binpb", "bounds.options", "tools.yaml", "prompt.md"};
    // A plugin that only reads has no rules: nothing of it is judged. Nina refuses a deed in such a folder.
    if (QFileInfo::exists(nina + "/rules") || QFileInfo::exists(nina + "/readings.yaml"))
        parts << "readings.yaml" << "rules/domain.yaml" << "rules/build/sha256";
    for (const auto& part : parts)
        if (!QFileInfo(nina + "/" + part).isFile()) return QString("nina/%1 is missing").arg(part);
    const auto size = QFileInfo(nina + "/prompt.md").size();
    return size > 2048 ? QString("nina/prompt.md has %1 bytes; Nina takes 2048").arg(size) : QString();
}

// A persona is these files and no others (nina-car core/carcore/personapack, whose packer has the same rule).
static QString personaProblem(const QString& dir) {
    static const QRegularExpression frame("\\A[a-z][a-z0-9-]*/(neutral|talk-a|talk-b|blink|smile|depth)\\.webp\\z");
    QStringList must{"plugin.yaml", "persona.yaml", "persona.md", "temperament.yaml", "ontology.yaml", "CREDIT.md"};
    QSet<QString> faces;
    qint64 size = 0;
    for (const auto& file : below(dir)) {
        size += QFileInfo(dir + "/" + file).size();
        if (must.removeAll(file)) continue;
        if (!frame.match(file).hasMatch()) return file + " is nothing that a persona has";
        faces.insert(file.section('/', 0, 0));
    }
    if (!must.isEmpty()) return must.first() + " is missing";
    if (faces.isEmpty()) return "it has no face";
    for (const auto& face : faces)
        if (!QFileInfo::exists(dir + "/" + face + "/neutral.webp")) return face + "/neutral.webp is missing";
    return size > 8 << 20 ? QString("it has %1 bytes; a persona has at most 8 MiB").arg(size) : QString();
}

// A listing at one commit is the same listing at the next; another address is another one.
static QString listingOf(const QString& from) {
    return QString(from).remove(QRegularExpression("/[0-9a-f]{40}\\z"));
}

// Two listings may have one name for two things: an update comes from where the plugin came from.
void Store::sameListing(const QString& name, const QString& from) const {
    if (!installed().contains(name)) return;
    QFile file(home(name) + "/" + Record);
    const auto its = file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object()["from"].toString() : QString();
    if (its.isEmpty()) throw Refused(name + " is installed, and where from is not known; remove it first");
    if (listingOf(its) != listingOf(from)) throw Refused(name + " came from " + listingOf(its) + ", not from " + listingOf(from) + "; remove it first");
}

// What has to be installed for `name`, those it brings before it.
void Store::collect(const Listing& listing, const QString& name, const QString& version, QStringList& path,
                    QList<Listed>& out) const {
    if (path.contains(name)) throw Refused(path.join(" brings ") + " brings " + name + ": a circle");
    if (std::any_of(out.begin(), out.end(), [&](const auto& p) { return p.name == name; })) return;
    if (!path.isEmpty() && (carried().contains(name) || installed().contains(name))) return;
    const auto plugin = listing.find(name, version);
    if (const auto why = unfit(plugin); !why.isEmpty()) throw Refused(name + " " + plugin.version + ": " + why);
    path.append(name);
    for (const auto& other : plugin.brings) collect(listing, other, {}, path, out);
    path.removeLast();
    out.append(plugin);
}

void Store::stage(const Listing& listing, const Listed& listed, const QString& from) const {
    const auto dir = staging(listed.name);
    auto plugin = listed;
    plugin.files.removeIf([&](const ListedFile& f) {
        return f.path.startsWith("view/") && !f.path.startsWith("view/" + device_.machine + "/");
    });
    for (const auto& file : plugin.files) {
        if (file.path == Record) throw Refused(file.path + " is this tool's own name");
        QFile out(dir + "/" + file.path);
        if (!QDir().mkpath(QFileInfo(out).path()) || !out.open(QIODevice::WriteOnly | QIODevice::NewOnly))
            throw Refused(file.path + " cannot be written: " + out.errorString());
        listing.fetch(plugin, file, out);
        if (!out.flush()) throw Refused(file.path + " cannot be written: " + out.errorString());
        out.close();
        flush(out.fileName());
    }
    // As Core will read it, by the same code.
    const auto read = readPlugin(dir);
    const auto& m = read.manifest;
    const auto fault = [&](const QString& why) { return Refused(plugin.name + " " + plugin.version + ": " + why); };
    if (read.outcome == PluginRead::Refused) throw fault(read.reason);
    if (!plugin.targets.contains("ivx") || read.reason.startsWith("targets")) throw fault("it is not for ivx");
    if (m.version != plugin.version) throw fault("its plugin.yaml says version " + m.version);
    if (m.preinstalled != plugin.preinstalled || m.removable != plugin.removable)
        throw fault("the listing says otherwise than its plugin.yaml whether it is preinstalled or removable");
    if (m.rules) throw fault("it brings rules for Nina (skill), which this version does not install");
    if (const auto why = unmet(m, platform_); !why.isEmpty()) throw fault(why);
    if (const auto why = m.persona.isEmpty() ? QString() : personaProblem(dir); !why.isEmpty()) throw fault(why);
    if (const auto why = ninaProblem(dir + "/nina"); !why.isEmpty()) throw fault(why);
    // What only one can have, of those that are there or come with it. IVI Core would leave this one out.
    for (const auto& other : pluginDirs({places_.image, places_.installed, staging()})) {
        if (other.shadowed || other.name == plugin.name) continue;
        const auto its = readPlugin(other.path).manifest;
        if (m.id && its.id == m.id) throw fault(QString("its id %1 is %2's").arg(m.id).arg(other.name));
        if (read.outcome == PluginRead::Loaded && !m.qml.isEmpty() && its.qml == m.qml) throw fault("its view.qml " + m.qml + " is " + other.name + "'s");
    }
    if (read.outcome == PluginRead::Loaded) {
        if (!plugin.views.contains(device_.machine + " " + device_.qt)) throw fault("the listing does not name its view");
        if (const auto why = viewProblem(m); !why.isEmpty()) throw fault(why);
    }

    QFile record(dir + "/" + Record);
    const auto text = QJsonDocument(json(plugin, from)).toJson();
    if (!record.open(QIODevice::WriteOnly) || record.write(text) != text.size() || !record.flush())
        throw Refused(QString(Record) + " cannot be written: " + record.errorString());
    record.close();
    flush(record.fileName());
    QDirIterator folders(dir, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (folders.hasNext()) flush(folders.next());
    flush(dir);
}

// One step: before it the old plugin or none is there, after it the new one.
void Store::place(const QString& name) const {
    const bool update = QFileInfo::exists(home(name));
    rename(staging(name), home(name), update ? RENAME_EXCHANGE : RENAME_NOREPLACE);
    flush(places_.installed);
}

QStringList Store::install(const Listing& listing, const QString& name, const QString& version, const QString& from) {
    begin();
    QStringList path, out;
    QList<Listed> plugins;
    collect(listing, name, version, path, plugins);
    for (const auto& p : plugins) sameListing(p.name, from);
    qint64 size = 0;
    for (const auto& p : plugins)
        for (const auto& f : p.files) size += f.size;
    if (const auto left = QStorageInfo(places_.installed).bytesAvailable(); size > left)
        throw Refused(QString("%1 bytes are needed and %2 are left").arg(size).arg(left));
    try {
        for (const auto& p : plugins) stage(listing, p, from);
        for (const auto& p : plugins) {
            place(p.name);
            out.append(p.name + " " + p.version);
        }
    } catch (const Refused&) {
        QDir(staging()).removeRecursively();
        throw;
    }
    clear(staging());
    return out;
}

void Store::remove(const QString& name) {
    begin();
    if (carried().contains(name)) throw Refused(name + " is the image's and cannot be removed");
    if (!installed().contains(name)) throw Refused(name + " is not installed");
    // Its own word, not the listing's of today. One that cannot be read may go.
    if (const auto its = readPlugin(home(name)); its.outcome != PluginRead::Refused && !its.manifest.removable)
        throw Refused(name + " belongs to the car and cannot be removed; it can be updated");
    for (const auto& other : installed()) {
        if (other == name) continue;
        QStringList brings;
        try {
            brings = record(other).brings;
        } catch (const Refused&) {}  // without a record nothing is known to hang on it
        if (brings.contains(name)) throw Refused(other + " needs it; remove that first");
    }
    // Its settings and what else it kept, first: if this is cut short, the plugin is still
    // there to be removed again. An update keeps them.
    if (const QFileInfo kept(places_.state + "/" + name); kept.isSymLink()) throw Refused(kept.filePath() + " is a link");
    else if (kept.exists()) clear(kept.filePath());
    if (!QDir().mkpath(staging())) throw Refused(staging() + " cannot be made");
    rename(home(name), staging(name), RENAME_NOREPLACE);
    flush(places_.installed);
    clear(staging());
}

QStringList Store::check(const QString& tree, const std::function<void(const QString&, const QString&)>& note) {
    const auto device = readDevice(tree + DeviceFile, true);
    if (!device.problem.isEmpty()) throw Refused(device.problem);
    const auto platform = readPlatform(tree + Places().services, device.facilities);
    QStringList wrong = platform.refused;
    const auto dirs = pluginDirs({tree + ImagePlugins});
    if (dirs.isEmpty()) throw Refused(tree + ImagePlugins + " has no plugin");
    std::map<uint32_t, QString> ids;
    std::map<QString, QString> modules;
    for (const auto& dir : dirs) {
        const auto read = readPlugin(dir.path, device.machine);
        const auto& m = read.manifest;
        const auto fault = [&](const QString& why) { wrong.append(dir.name + ": " + why); };
        if (read.outcome == PluginRead::Refused) {
            fault(read.reason);
            continue;
        }
        if (m.id)
            if (const auto [first, is] = ids.emplace(m.id, dir.name); !is) fault(QString("its id %1 is %2's").arg(m.id).arg(first->second));
        if (read.outcome == PluginRead::Loaded && !m.qml.isEmpty())
            if (const auto [first, is] = modules.emplace(m.qml, dir.name); !is) fault("its view.qml " + m.qml + " is " + first->second + "'s");
        if (const auto why = m.persona.isEmpty() ? QString() : personaProblem(dir.path); !why.isEmpty()) fault(why);
        if (const auto why = ninaProblem(dir.path + "/nina"); !why.isEmpty()) fault(why);
        note(dir.name, unmet(m, platform));
    }
    return wrong;
}

QStringList Store::verify(const QString& name) const {
    QStringList wrong;
    Listed listed;
    try {
        listed = record(name);
    } catch (const Refused& refused) {
        return {refused.what()};
    }
    auto there = below(home(name));
    there.removeAll(Record);
    for (const auto& file : listed.files) {
        QFile in(home(name) + "/" + file.path);
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if (!there.removeAll(file.path)) wrong.append(file.path + " is missing");
        else if (QFileInfo(in).isSymLink()) wrong.append(file.path + " is a link");
        else if (!in.open(QIODevice::ReadOnly) || !hash.addData(&in)) wrong.append(file.path + " cannot be read");
        else if (hash.result().toHex() != file.sha256) wrong.append(file.path + " was changed");
    }
    for (const auto& path : there) wrong.append(path + " was added");
    return wrong;
}

}  // namespace ivx
