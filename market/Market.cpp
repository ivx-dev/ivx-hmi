#include "Market.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QStorageInfo>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

namespace ivx {
namespace {

constexpr qint64 MaxPackage = 1ll << 30;
constexpr int MaxTold = 100;  // plugins in an answer, with their pictures: IVI Core reads 4 MB of one, and 32 plugins
constexpr auto Name = "\\A[a-z][a-z0-9-]{0,47}\\z";
constexpr auto Number = "\\A[0-9]{1,6}\\.[0-9]{1,6}\\.[0-9]{1,6}\\z";

bool is(const QString& text, const char* pattern) { return QRegularExpression(pattern).match(text).hasMatch(); }

QByteArray read(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

}  // namespace

QJsonObject object(const QString& path) { return QJsonDocument::fromJson(read(path)).object(); }

void write(const QString& path, const QByteArray& text) {
    QFile f(path + ".new");
    if (!f.open(QIODevice::WriteOnly) || f.write(text) != text.size() || !f.flush() || ::fsync(f.handle()) != 0) throw Refused(path + " cannot be written: " + f.errorString());
    f.close();
    if (::rename(QFile::encodeName(f.fileName()).constData(), QFile::encodeName(path).constData()) != 0) throw Refused(path + " cannot be written: " + std::strerror(errno));
}

static QStringList list(const QJsonValue& value) {
    QStringList out;
    for (const auto one : value.toArray()) out.append(one.toString());
    return out;
}

// Alone at it, with nothing left of an earlier one; what came of it is kept, for the System UI may start anew before it is asked.
class Market::Work {
public:
    Work(const Market& market, const QString& what, const QString& name) : market_(market), what_(what), name_(name) {
        if (!QDir().mkpath(market.places_.state)) throw Refused(market.places_.state + " cannot be made");
        lock_ = ::open(QFile::encodeName(market.file(".lock")).constData(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
        if (lock_ < 0) throw Refused(market.places_.state + " cannot be written: " + std::strerror(errno));
        if (::flock(lock_, LOCK_EX | LOCK_NB) != 0) {
            ::close(lock_);
            throw Refused("another change of the plugins is at work");
        }
        QDir(market.file("get")).removeRecursively();
        try {
            if (!QDir().mkpath(market.file("get"))) throw Refused(market.file("get") + " cannot be made");
            tell("doing.json", {{"what", what_}, {"name", name_}});
        } catch (...) {
            ::close(lock_);
            throw;
        }
    }
    ~Work() {
        QDir(market_.file("get")).removeRecursively();
        QFile::remove(market_.file("doing.json"));
        ::close(lock_);
    }
    template <class Do> QString run(Do&& act) {
        try {
            const QString said = act();
            tell("last.json", {{"what", what_}, {"name", name_}, {"done", true}, {"said", said}});
            return said;
        } catch (const Refused& refused) {
            tell("last.json", {{"what", what_}, {"name", name_}, {"done", false}, {"said", refused.what()}});
            throw;
        }
    }

private:
    void tell(const char* file, const QJsonObject& what) const { write(market_.file(file), QJsonDocument(what).toJson(QJsonDocument::Compact)); }
    const Market& market_;
    const QString what_, name_;
    int lock_ = -1;
};

PluginManifest Market::installed(const QString& name) const {
    const auto dir = places_.plugins + "/" + name;
    if (!is(name, Name) || !QFileInfo(dir).isDir()) return {};
    auto read = readPlugin(dir);
    if (read.outcome == PluginRead::Refused) read.manifest.name = name;  // it is there and is no good: it may go
    return read.manifest;
}

// THE CHANGE-OVER (README.md), in this one place: once the station's depot has answered, the signed listing counts for nothing.
bool Market::depot() const { return QFile::exists(file("depot.json")); }

QList<QJsonObject> Market::assets() const {
    if (!depot()) return listing().assets();
    QList<QJsonObject> out;
    for (const auto one : object(file("depot.json"))["assets"].toArray()) out.append(one.toObject());
    return out;
}

// Of each plugin the newest version that is for this car: its shell's interface, its Qt, its machine, and the parts that it has. Where none is,
// the newest, and why not. The package itself is asked all of it again (ivx-bundle): this only spares a person what would be refused. So does the
// highest version that this car ever ran, of which the updater alone knows: without its word every version is offered.
std::map<QString, Market::Offer> Market::offers() const {
    const auto device = readDevice(places_.platform);
    const auto services = readPlatform(places_.services, device.facilities).services;
    const auto interface = QString::fromUtf8(read(places_.interface).trimmed());
    const auto all = assets();
    std::map<QString, QVersionNumber> highest;
    if (QByteArray said; !all.isEmpty() && bundle({"highest"}, &said).isEmpty())
        for (const auto& line : QString::fromUtf8(said).split('\n'))
            if (const auto words = line.split(' '); words.size() == 2 && is(words[1], Number)) highest[words[0]] = QVersionNumber::fromString(words[1]);
    std::map<QString, Offer> out;
    for (const auto& asset : all) {
        const auto name = asset["name"].toString();
        const auto about = asset["about"].toObject(), its = asset["signed"].toObject();
        if (!is(name, Name) || !is(asset["version"].toString(), Number)) continue;
        Offer one{asset, QVersionNumber::fromString(asset["version"].toString()), {}};
        const auto no = [&](bool so, const QString& why) { if (so && one.why.isEmpty()) one.why = why; };
        no(!device.problem.isEmpty(), "this car does not say what it is: " + device.problem);
        // A person who can stand in for Nina is files alone, of no interface, Qt or machine.
        const bool files = !about.contains("interface") && !about.contains("qt");
        no(!files && (interface.isEmpty() || about["interface"] != interface), "it is made for another version of the car's software");
        no(!files && about["qt"] != device.qt, "it is made for another version of the car's software (Qt)");
        for (const auto& need : list(about["needs"])) no(!device.facilities.contains(need), "it needs " + need + ", which this car does not have");
        // The keys of its plugin.yaml younger than the interface number (release.py): an older IVI Core refuses a manifest with one.
        for (const auto& key : list(about["keys"])) no(!key.startsWith("system.") || !systemKeys().contains(key.mid(7)), "it needs a newer version of the car's software (" + key + ")");
        for (const auto& need : list(about["services"])) no(!services.count(need), "it needs " + need + ", which this car does not have");
        const auto size = its["size"].toInteger();
        no(asset["machine"] != (files ? QStringLiteral("any") : device.machine) || !is(its["file"].toString(), "\\A[A-Za-z0-9][A-Za-z0-9._+-]*\\.mender\\z") || size < 1 || size > MaxPackage ||
               !is(its["sha256"].toString(), "\\A[0-9a-f]{64}\\z"), "it has no package for this car");
        no(one.version < highest[name], "this car had a newer version of it already, and takes no older one");
        auto& best = out[name];
        const bool fits = one.why.isEmpty(), had = !best.version.isNull() && best.why.isEmpty();
        if (best.version.isNull() || fits > had || (fits == had && one.version > best.version)) best = one;
    }
    return out;
}

QJsonObject Market::now() const {
    const QFileInfo last(file("last.json"));
    const auto ago = last.lastModified().secsTo(QDateTime::currentDateTime());
    const auto old = listing();
    QJsonObject out{{"there", depot() || station_.there() || old.there()}, {"valid", depot() || old.valid()}, {"number", depot() ? 0 : old.number()},
                    {"last", ago < 120 ? object(last.filePath()) : QJsonObject()}};
    const int lock = ::open(QFile::encodeName(file(".lock")).constData(), O_RDONLY | O_CLOEXEC);
    if (lock >= 0) {
        if (::flock(lock, LOCK_SH | LOCK_NB) != 0) out["doing"] = object(file("doing.json"));
        ::close(lock);
    }
    QJsonArray plugins;
    for (const auto& [name, one] : offers()) {
        if (plugins.size() == MaxTold) break;
        // Nobody has signed these words: each is cut to what the page has room for, and what is not as it must be is left out.
        const auto about = one.asset["about"].toObject();
        const auto category = about["category"].toString();
        QJsonObject row{{"name", name}, {"category", is(category, "\\A[a-z][a-z0-9-]*(/[a-z][a-z0-9-]*)?\\z") && category.size() < 48 ? category : QString()},
                        {"about", about["description"].toString().left(400).simplified().left(199)}, {"removable", about["removable"].toBool(true)},
                        {"version", one.why.isEmpty() ? one.version.toString() : QString()}, {"why", one.why.simplified().left(199)}};
        if (const auto avatar = about["avatar"].toString(); isAvatar(QByteArray::fromBase64(avatar.toLatin1()))) row["avatar"] = avatar;
        if (const auto title = about["title"].toString().simplified(); !title.isEmpty() && title.size() <= 12) row["title"] = title;  // as long as `view.title` may be
        plugins.append(row);
    }
    out["plugins"] = plugins;
    return out;
}

QString Market::bundle(const QStringList& words, QByteArray* out) const {
    QProcess p;
    p.start(places_.bundle, words);
    if (!p.waitForStarted()) return "this car's software cannot install a plugin yet";
    p.closeWriteChannel();
    p.waitForFinished(-1);  // it has its own ends, and the way back
    if (out) *out = p.readAllStandardOutput();
    if (p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0) return {};
    auto said = QString::fromUtf8(p.readAllStandardError()).trimmed().section('\n', -1).trimmed();
    if (const QString name = QFileInfo(places_.bundle).fileName() + ": "; said.startsWith(name)) said = said.mid(name.size());
    return said.isEmpty() ? "it did not work, and nobody said why" : said;
}

// No answer is no yes. What it says goes nowhere: our own output is the connection.
bool Market::parked() const {
    QProcess p;
    p.start(places_.parked, {"--is", "PARKED"});
    return p.waitForFinished(10000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
}

// The package, then what it kept: an update keeps that, a person who removes it does not.
void Market::drop(const QString& name) const {
    if (const auto why = bundle({"remove", name}); !why.isEmpty()) throw Refused(why);
    const QFileInfo kept(places_.kept + "/" + name);
    if (kept.isDir() && !kept.isSymLink() && !QDir(kept.filePath()).removeRecursively())
        std::fprintf(stderr, "ivx-plugind: %s cannot be removed\n", qPrintable(kept.filePath()));
}

// What the fleet's operators have withdrawn for good, with that word: of what a person added, just that version, and only while the car stands. That
// something is missing in an answer means nothing, and what the car says of itself comes first: `removable: false` stays.
void Market::takeOut(const QList<QJsonObject>& assets) const {
    const auto machine = readDevice(places_.platform).machine;
    for (const auto& one : assets) {
        const auto name = one["name"].toString(), version = one["version"].toString();
        if (one["state"] != "withdrawn" || one["remove"] != true || (one["machine"] != machine && one["machine"] != "any")) continue;
        const auto its = installed(name);
        QByteArray mine;
        if (its.name.isEmpty() || its.version != version || !its.removable || !parked() || !bundle({"mine"}, &mine).isEmpty() ||
            !mine.split('\n').contains(("added " + name + " " + version).toUtf8())) continue;
        try {
            drop(name);
            std::fprintf(stderr, "ivx-plugind: %s %s is withdrawn and was removed\n", qPrintable(name), qPrintable(version));
        } catch (const Refused& refused) {  // the next time
            std::fprintf(stderr, "ivx-plugind: %s %s is withdrawn and stays: %s\n", qPrintable(name), qPrintable(version), refused.what());
        }
    }
}

QString Market::refresh() {
    Work work(*this, "refresh", {});
    return work.run([&]() -> QString {
        QList<QJsonObject> all;
        try {
            all = station_.assets("plugin");
        } catch (const NoDepot&) {
            if (depot()) throw;
            return listing().take(file("get"), [this](const QStringList& words, QByteArray* out) { return bundle(words, out); });
        }
        QJsonArray offered;
        for (const auto& one : all)
            if (Station::offered(one)) offered.append(one);
        write(file("depot.json"), QJsonDocument(QJsonObject{{"assets", offered}}).toJson(QJsonDocument::Compact));
        for (const char* old : {"listing.json", "source.json", "source-listing.json"}) QFile::remove(file(old));
        takeOut(all);
        return "the marketplace is up to date";
    });
}

QString Market::install(const QString& name) {
    if (!is(name, Name)) throw Refused("that is no plugin's name");
    Work work(*this, "install", name);
    return work.run([&]() -> QString {
        const auto all = offers();
        const auto at = all.find(name);
        if (at == all.end()) throw Refused(name + " is not in the marketplace");
        if (!depot() && !listing().valid()) throw Refused("the marketplace's listing is out of date: check again");
        const auto& best = at->second;
        const auto version = best.version.toString();
        const auto had = installed(name);
        if (!had.name.isEmpty() && best.version <= QVersionNumber::fromString(had.version)) throw Refused(name + " " + had.version + " is the newest there is");
        if (!best.why.isEmpty()) throw Refused(name + " is not for this car: " + best.why);
        if (!parked()) throw Refused("only while the car is parked");
        const auto its = best.asset["signed"].toObject();
        const auto size = its["size"].toInteger();
        if (const auto left = QStorageInfo(places_.state).bytesAvailable(); left < 4 * size)
            throw Refused(QString("there is not enough room: %1 MB are left").arg(left >> 20));
        QFile package(file("get/") + its["file"].toString());
        if (!package.open(QIODevice::ReadWrite)) throw Refused(package.fileName() + " cannot be written: " + package.errorString());
        depot() ? station_.load(best.asset, package) : listing().load(best.asset, package);
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if (!package.seek(0) || !hash.addData(&package) || package.size() != size || hash.result().toHex() != its["sha256"].toString().toLatin1())
            throw Refused(name + " " + version + " came broken: check again");
        package.close();
        if (!parked()) throw Refused("only while the car is parked");
        // Signed is each package of the fleet: that it is the one asked for, the module sees by the name and the version inside it.
        if (const auto why = bundle({"plugin", package.fileName(), name, version}); !why.isEmpty()) throw Refused(why);
        if (installed(name).version != version) throw Refused(name + " " + version + " was laid and is not there");
        return name + " " + version + " installed";
    });
}

QString Market::remove(const QString& name) {
    if (!is(name, Name)) throw Refused("that is no plugin's name");
    Work work(*this, "remove", name);
    return work.run([&]() -> QString {
        const auto its = installed(name);
        if (its.name.isEmpty()) throw Refused(name + " is not installed");
        if (!its.removable) throw Refused(name + " belongs to the car and cannot be removed");
        if (!parked()) throw Refused("only while the car is parked");
        drop(name);
        return name + " removed";
    });
}

// What is off is the updater's to keep (ivx-bundle, /var/lib/ivx/switched-off): it is who lays and starts the plugins. Unlike a
// change of what is installed this may be while the car drives.
QString Market::turn(const QString& name, bool on) {
    if (!is(name, Name)) throw Refused("that is no plugin's name");
    Work work(*this, on ? "on" : "off", name);
    return work.run([&]() -> QString {
        const auto its = installed(name);
        if (its.name.isEmpty()) throw Refused(name + " is not installed");
        if (!its.removable) throw Refused(name + " belongs to the car and cannot be switched off");
        if (const auto why = bundle({on ? "on" : "off", name}); !why.isEmpty()) throw Refused(why);
        return name + (on ? " is switched on" : " is switched off");
    });
}

}  // namespace ivx
