#include "Market.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStorageInfo>
#include <QTimeZone>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

namespace ivx {
namespace {

constexpr qint64 MaxListing = 4 << 20;
constexpr qint64 MaxPackage = 1ll << 30;
constexpr auto Name = "\\A[a-z][a-z0-9-]{0,47}\\z";
constexpr auto Number = "\\A[0-9]{1,6}\\.[0-9]{1,6}\\.[0-9]{1,6}\\z";

bool is(const QString& text, const char* pattern) { return QRegularExpression(pattern).match(text).hasMatch(); }

QByteArray read(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QJsonObject object(const QString& path) { return QJsonDocument::fromJson(read(path)).object(); }

// Whole or not at all, and on the disk.
void write(const QString& path, const QByteArray& text) {
    QFile f(path + ".new");
    if (!f.open(QIODevice::WriteOnly) || f.write(text) != text.size() || !f.flush() || ::fsync(f.handle()) != 0) throw Refused(path + " cannot be written: " + f.errorString());
    f.close();
    if (::rename(QFile::encodeName(f.fileName()).constData(), QFile::encodeName(path).constData()) != 0) throw Refused(path + " cannot be written: " + std::strerror(errno));
}

QStringList list(const QJsonValue& value) {
    QStringList out;
    for (const auto one : value.toArray()) out.append(one.toString());
    return out;
}

// Why this is no listing; empty: it is one. Of an entry's versions each is looked at when it is offered.
QString problem(const QJsonObject& listing) {
    if (listing["schema"] != 2) return "it is not of schema 2";
    if (!listing["number"].isDouble() || listing["number"].toInteger() < 1) return "it has no number";
    if (!QDate::fromString(listing["valid_until"].toString(), Qt::ISODate).isValid()) return "it does not say how long it is valid";
    if (!listing["plugins"].isArray()) return "it has no plugins";
    QSet<QString> names;
    for (const auto one : listing["plugins"].toArray()) {
        const auto name = one.toObject()["name"].toString();
        if (!is(name, Name)) return "a plugin's name is not valid";
        if (names.contains(name)) return "it has twice: " + name;
        names.insert(name);
    }
    return {};
}

bool valid(const QJsonObject& listing) {
    return QDateTime::currentDateTimeUtc().date() <= QDate::fromString(listing["valid_until"].toString(), Qt::ISODate);
}

QJsonObject entry(const QJsonObject& listing, const QString& name) {
    for (const auto one : listing["plugins"].toArray())
        if (one.toObject()["name"] == name) return one.toObject();
    return {};
}

}  // namespace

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

QJsonObject Market::listing() const {
    const auto out = object(file("listing.json"));
    return out.isEmpty() || !problem(out).isEmpty() ? QJsonObject() : out;
}

PluginManifest Market::installed(const QString& name) const {
    const auto dir = places_.plugins + "/" + name;
    if (!is(name, Name) || !QFileInfo(dir).isDir()) return {};
    auto read = readPlugin(dir);
    if (read.outcome == PluginRead::Refused) read.manifest.name = name;  // it is there and is no good: it may go
    return read.manifest;
}

// The newest version that is for this car: its shell's interface, its Qt, its machine, and the parts that it has.
Market::Offer Market::offer(const QJsonObject& of) const {
    const auto device = readDevice(places_.platform);
    if (!device.problem.isEmpty()) return {.why = "this car does not say what it is: " + device.problem};
    const auto services = readPlatform(places_.services, device.facilities).services;
    const auto interface = QString::fromUtf8(read(places_.interface).trimmed());
    Offer best, no;
    for (const auto value : of["versions"].toArray()) {
        const auto v = value.toObject();
        Offer one;
        if (!is(v["version"].toString(), Number)) continue;
        one.version = QVersionNumber::fromString(v["version"].toString());
        if (interface.isEmpty() || v["interface"] != interface) one.why = "it is made for another version of the car's software";
        else if (v["qt"] != device.qt) one.why = "it is made for another version of the car's software (Qt)";
        for (const auto& need : list(v["needs"]))
            if (one.why.isEmpty() && !device.facilities.contains(need)) one.why = "it needs " + need + ", which this car does not have";
        for (const auto& need : list(v["services"]))
            if (one.why.isEmpty() && !services.count(need)) one.why = "it needs " + need + ", which this car does not have";
        for (const auto value : v["packages"].toArray()) {
            const auto p = value.toObject();
            if (p["machine"] != device.machine) continue;
            one.file = p["file"].toString();
            one.size = p["size"].toInteger();
            one.sha256 = p["sha256"].toString().toLatin1();
        }
        if (one.why.isEmpty() && (!is(one.file, "\\A[A-Za-z0-9][A-Za-z0-9._+-]*\\.mender\\z") || one.size < 1 || one.size > MaxPackage || !is(one.sha256, "\\A[0-9a-f]{64}\\z")))
            one.why = "it has no package for this car";
        auto& to = one.why.isEmpty() ? best : no;
        if (to.version.isNull() || one.version > to.version) to = one;
    }
    if (!best.version.isNull()) return best;
    if (no.version.isNull()) no.why = "the listing has no version of it";
    no.version = {};
    return no;
}

QJsonObject Market::now() const {
    const auto config = object(places_.config);
    const auto has = listing();
    const QFileInfo last(file("last.json"));
    const auto ago = last.lastModified().secsTo(QDateTime::currentDateTime());
    QJsonObject out{{"there", !config["server"].toString().isEmpty()}, {"number", has["number"].toInteger()}, {"valid", !has.isEmpty() && valid(has)},
                    {"last", ago < 120 ? object(last.filePath()) : QJsonObject()}};
    const int lock = ::open(QFile::encodeName(file(".lock")).constData(), O_RDONLY | O_CLOEXEC);
    if (lock >= 0) {
        if (::flock(lock, LOCK_SH | LOCK_NB) != 0) out["doing"] = object(file("doing.json"));
        ::close(lock);
    }
    QJsonArray all;
    for (const auto value : has["plugins"].toArray()) {
        const auto one = value.toObject();
        const auto best = offer(one);
        all.append(QJsonObject{{"name", one["name"]}, {"category", one["category"].toString()}, {"about", one["description"].toString().simplified()},
                               {"removable", one["removable"].toBool(true)}, {"version", best.version.toString()}, {"why", best.why}});
    }
    out["plugins"] = all;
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

QString Market::refresh() {
    Work work(*this, "refresh", {});
    return work.run([&]() -> QString {
        const auto config = object(places_.config);
        const auto server = config["server"].toString();
        if (server.isEmpty()) throw Refused("this car has no marketplace");
        if (QUrl(server).scheme() != places_.scheme) throw Refused("the marketplace's address is not " + places_.scheme + "://");
        const auto path = file("get/marketplace.mender");
        QFile artifact(path);
        if (!artifact.open(QIODevice::WriteOnly)) throw Refused(path + " cannot be written: " + artifact.errorString());
        fetch(QUrl(server + "/marketplace.mender"), MaxListing, artifact, config["ca"].toString());
        artifact.close();
        // Whose it is, says the module, with Mender's own tool and the keys of the car's security zone.
        QByteArray bytes;
        if (const auto why = bundle({"listing", path}, &bytes); !why.isEmpty()) throw Refused("the marketplace's listing is not taken: " + why);
        const auto next = QJsonDocument::fromJson(bytes).object();
        if (const auto why = problem(next); !why.isEmpty()) throw Refused("the marketplace's listing is not taken: " + why);
        const auto had = listing();
        const auto number = next["number"].toInteger(), before = had["number"].toInteger();
        if (number < before) throw Refused("the marketplace's listing is older than the one that this car has");
        if (number == before && next != had) throw Refused("the marketplace has two listings of one number");
        write(file("listing.json"), bytes);
        if (!valid(next)) return "the marketplace's listing is out of date: nothing can be installed from it";
        // What it does not have any more goes, without a word: of what a person added, and only while the car stands.
        QByteArray mine;
        if (!parked() || !bundle({"mine"}, &mine).isEmpty()) return "the marketplace is up to date";
        for (const auto& line : QString::fromUtf8(mine).split('\n')) {
            const auto words = line.split(' ');
            if (words[0] != "added" || !entry(next, words.value(1)).isEmpty()) continue;
            const auto its = installed(words.value(1));
            if (its.name.isEmpty() || !its.removable) continue;
            try {
                drop(its.name);
                std::fprintf(stderr, "ivx-plugind: %s is not in the marketplace any more and was removed\n", qPrintable(its.name));
            } catch (const Refused& refused) {  // the next time
                std::fprintf(stderr, "ivx-plugind: %s is not in the marketplace any more and stays: %s\n", qPrintable(its.name), refused.what());
            }
        }
        return "the marketplace is up to date";
    });
}

QString Market::install(const QString& name) {
    if (!is(name, Name)) throw Refused("that is no plugin's name");
    Work work(*this, "install", name);
    return work.run([&]() -> QString {
        const auto has = listing();
        const auto of = entry(has, name);
        if (of.isEmpty()) throw Refused(name + " is not in the marketplace");
        if (!valid(has)) throw Refused("the marketplace's listing is out of date: check again");
        const auto best = offer(of);
        if (best.version.isNull()) throw Refused(name + " is not for this car: " + best.why);
        const auto version = best.version.toString();
        const auto had = installed(name);
        if (!had.name.isEmpty() && best.version <= QVersionNumber::fromString(had.version)) throw Refused(name + " " + had.version + " is the newest there is");
        const auto config = object(places_.config);
        const QUrl from(config["server"].toString() + "/" + best.file);
        if (from.scheme() != places_.scheme) throw Refused("the marketplace's address is not " + places_.scheme + "://");
        if (!parked()) throw Refused("only while the car is parked");
        if (const auto left = QStorageInfo(places_.state).bytesAvailable(); left < 4 * best.size)
            throw Refused(QString("there is not enough room: %1 MB are left").arg(left >> 20));
        const auto path = file("get/") + best.file;
        QFile package(path);
        if (!package.open(QIODevice::WriteOnly)) throw Refused(path + " cannot be written: " + package.errorString());
        const auto hash = fetch(from, best.size, package, config["ca"].toString());
        package.close();
        if (package.size() != best.size || hash != best.sha256) throw Refused(best.file + " is not the file of the listing");
        if (!parked()) throw Refused("only while the car is parked");
        if (const auto why = bundle({"plugin", path}); !why.isEmpty()) throw Refused(why);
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

}  // namespace ivx
