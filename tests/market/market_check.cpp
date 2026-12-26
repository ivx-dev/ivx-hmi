// ivx-plugind (market/README.md), asked as the System UI asks it, over a socket. A shell script stands in for ivx-bundle: it takes for
// signed what begins with the line SIGNED, and lays a plugin's folder.
#include "../plugin/Support.h"
#include "Plugin.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDirIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimeZone>
#include <csignal>
#include <cstdio>
#include <pwd.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

static QString root, tool, user;
static QByteArray scheme = "file";  // the product's is https, and only it

static QByteArray read(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
static QByteArray sum(const QByteArray& bytes) { return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex(); }

// The program with one end of a socket pair as its standard input and output, as systemd starts it.
struct Asked {
    int fd = -1;
    pid_t pid = -1;
    explicit Asked(const QByteArray& line, const QString& who = user) {
        int ends[2];
        if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, ends) != 0) return;
        QList<QByteArray> words{tool.toUtf8(), "--user", who.toUtf8()};
        for (const char* at : {"config", "state", "plugins", "platform", "services", "interface", "kept", "bundle", "parked"}) words << QByteArray("--") + at << (root + "/" + at).toUtf8();
        words << "--scheme" << scheme;
        std::vector<char*> args;
        for (auto& w : words) args.push_back(w.data());
        args.push_back(nullptr);
        pid = ::fork();
        if (pid == 0) {
            ::dup2(ends[1], 0);
            ::dup2(ends[1], 1);
            ::execv(args[0], args.data());
            ::_exit(127);
        }
        ::close(ends[1]);
        fd = ends[0];
        (void)!::write(fd, line.constData(), size_t(line.size()));
    }
    int ended() {
        int status = 0;
        if (pid > 0) ::waitpid(std::exchange(pid, -1), &status, 0);
        return status;
    }
    QJsonObject answer() {
        QByteArray all;
        char some[4096];
        for (ssize_t n; (n = ::read(fd, some, sizeof some)) > 0;) all += QByteArray(some, n);
        ::close(std::exchange(fd, -1));
        ended();
        return all.count('\n') == 1 ? QJsonDocument::fromJson(all).object() : QJsonObject{{"broken", QString::fromUtf8(all)}};
    }
};
static QJsonObject ask(const QByteArray& what, const QByteArray& name = {}) {
    return Asked("{\"do\": \"" + what + "\"" + (name.isEmpty() ? "" : ", \"name\": \"" + name + "\"") + "}\n").answer();
}
static bool done(const QJsonObject& got, const QString& said) {
    const bool right = got["done"] == true && got["said"].toString().contains(said);
    if (!right) qCritical() << "wanted" << said << "got" << got;
    return right;
}
static QStringList disk(const char* what = "plugins") {
    QStringList out;
    QDirIterator it(root + "/" + what, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const auto path = it.next();
        out << path + " " + sum(read(path));
    }
    out.sort();
    return out;
}
static bool refused(const QJsonObject& got, const QString& why, const QStringList& before) {
    const bool right = got["done"] == false && got["said"].toString().contains(why) && disk() == before && !QFile::exists(root + "/state/get") &&
                       !QFile::exists(root + "/state/doing.json");
    if (!right) qCritical() << "wanted" << why << "got" << got << (disk() == before);
    return right;
}

// The server is a folder: what a server answers wrong is tests/plugin-tool's, with the same Fetch.cpp.
static bool serve(const QString& file, const QByteArray& bytes) { return write(root + "/server/" + file, bytes); }

static const char* const Here =
#if defined(__aarch64__)
    "aarch64";
#else
    "x86_64";
#endif

struct Shop {
    QJsonArray plugins;
    int number = 0;
    QString until = QDateTime::currentDateTimeUtc().date().addDays(365).toString(Qt::ISODate);
    QByteArray mark = "SIGNED\n";
    QJsonObject version(const QByteArray& name, const QByteArray& v, const QByteArray& flags = {}, const QJsonObject& edit = {}) {
        const QByteArray bytes = "SIGNED\n" + name + " " + v + "\nname: " + name + "\nversion: " + v + "\ntargets: [ivx]\n" + flags;
        const auto file = QString::fromUtf8(name + "-" + v + ".mender");
        if (!serve(file, bytes)) qFatal("no server");
        QJsonObject out{{"version", QString::fromUtf8(v)}, {"interface", "0123456789abcdef"}, {"qt", "6.12.0"},
                        {"packages", QJsonArray{QJsonObject{{"machine", Here}, {"file", file}, {"size", bytes.size()}, {"sha256", QString::fromLatin1(sum(bytes))}}}}};
        for (const auto& key : edit.keys()) out[key] = edit[key];
        return out;
    }
    void put(const QByteArray& name, const QJsonArray& versions, const QJsonObject& edit = {}) {
        take(name);
        QJsonObject entry{{"name", QString::fromUtf8(name)}, {"category", "services"}, {"description", "what it is"}, {"versions", versions}};
        for (const auto& key : edit.keys()) entry[key] = edit[key];
        plugins.append(entry);
    }
    void take(const QByteArray& name) {
        plugins = [&] {
            QJsonArray out;
            for (const auto& one : plugins)
                if (one.toObject()["name"] != QString::fromUtf8(name)) out.append(one);
            return out;
        }();
    }
    bool publish(int to = 0) {
        number = to ? to : number + 1;
        return serve("marketplace.mender", mark + QJsonDocument(QJsonObject{{"schema", 2}, {"number", number}, {"valid_until", until}, {"plugins", plugins}}).toJson(QJsonDocument::Compact));
    }
};
static QJsonObject offered(const QString& name) {
    for (const auto& one : ask("now")["plugins"].toArray())
        if (one.toObject()["name"] == name) return one.toObject();
    return {};
}
static bool script(const QString& name, const QByteArray& text) {
    return write(root + "/" + name, "#!/bin/sh\n" + text) && QFile::setPermissions(root + "/" + name, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    CHECK(argc == 2);
    tool = argv[1];
    root = qEnvironmentVariable("TEST_TMPDIR") + "/market";
    const auto* me = ::getpwuid(::getuid());
    CHECK(me);
    user = me->pw_name;
    CHECK(write(root + "/platform", QByteArray("build: test\nmachine: ") + Here + "\nqt: 6.12.0\nfacilities: [ivx-view/2]\n"));
    CHECK(write(root + "/services/mpd.yaml", "name: mpd\nunit: mpd.service\nsocket: unix:///run/mpd/socket\n") && write(root + "/interface", "0123456789abcdef\n"));
    CHECK(write(root + "/plugins/settings/plugin.yaml", "name: settings\nversion: 0.1.0\ntargets: [ivx]\npreinstalled: true\nremovable: false\n"));
    CHECK(write(root + "/plugins/climate/plugin.yaml", "name: climate\nversion: 0.1.0\ntargets: [ivx]\n"));
    CHECK(write(root + "/mine", ""));
    const QByteArray R = root.toUtf8();
    const QByteArray bundle = "unset LD_LIBRARY_PATH\nR=" + R + "\necho \"$1 $(basename \"$2\")\" >> $R/calls\n"
        "bad() { echo 'ivx-bundle: looks at it' >&2; echo \"bundle: $1\" >&2; exit 1; }\n"
        "[ ! -e $R/fails ] || [ \"$1\" = mine ] || [ \"$1\" = listing ] || bad \"$(cat $R/fails)\"\n"
        "case $1 in\n"
        "listing | plugin) [ \"$(head -n 1 \"$2\")\" = SIGNED ] || bad 'not signed by this fleet' ;;\n"
        "esac\n"
        "[ ! -e $R/slow ] || [ $1 != plugin ] || { : > $R/begun; while [ -e $R/slow ]; do sleep 0.05; done; }\n"
        "case $1 in\n"
        "listing) tail -n +2 \"$2\" ;;\n"
        "plugin) set -- $(sed -n 2p \"$2\") \"$2\"; mkdir -p $R/plugins/$1; tail -n +3 \"$3\" > $R/plugins/$1/plugin.yaml\n"
        "  sed -i \"/ $1 /d\" $R/mine; echo \"added $1 $2\" >> $R/mine ;;\n"
        "remove) rm -r $R/plugins/$2; sed -i \"/ $2 /d\" $R/mine ;;\n"
        "mine) cat $R/mine ;;\n"
        "esac\n";
    CHECK(script("bundle", bundle) && script("parked", "echo it stands\n"));
    const auto calls = [] { return read(root + "/calls"); };
    const auto quiet = [] { return QFile::remove(root + "/calls") || true; };
    Shop shop;
    const auto start = disk();

    // MK-01: who may ask, and what.
    CHECK(Asked("{\"do\": \"now\"}\n", "nobody").answer()["said"] == "not for this user" && Asked("{\"do\": \"now\"}\n", "no-such-user").answer()["said"] == "not for this user");
    CHECK(Asked("{\"do\": \"now\"}\n").answer()["there"] == false);
    for (const char* line : {"", "{\"do\": \"now\"}", "x\n", "{}\n", "{\"do\": \"install\"}\n", "{\"do\": \"now\", \"name\": \"radio\"}\n", "{\"do\": \"install\", \"name\": \"radio\", \"version\": \"1.0.0\"}\n",
                             "{\"do\": \"install\", \"name\": \"radio\", \"server\": \"file:///tmp\"}\n", "{\"do\": \"install\", \"name\": [\"radio\"]}\n", "{\"do\": \"sell\", \"name\": \"radio\"}\n"}) {
        Asked one(line);
        ::shutdown(one.fd, SHUT_WR);
        CHECK(refused(one.answer(), "that is no request", start));
    }
    CHECK(refused(Asked(QByteArray(100000, 'x')).answer(), "that is no request", start));
    for (const char* name : {"../settings", "/etc", "Radio", "a b", ".", "radio;x"}) CHECK(refused(ask("install", name), "that is no plugin's name", start) && refused(ask("remove", name), "that is no plugin's name", start));
    CHECK(calls().isEmpty());
    std::puts("PASS MK-01 only the shell's user is answered, and only a request with a plugin's name and nothing else");

    // MK-02: the listing: the module says whose it is, it never gets older, and nothing is taken of one that is not taken.
    CHECK(refused(ask("refresh"), "this car has no marketplace", start) && refused(ask("install", "radio"), "radio is not in the marketplace", start));
    CHECK(write(root + "/config", ("{\"server\": \"file://" + root + "/server\"}").toUtf8()));
    CHECK(refused(ask("refresh"), "did not arrive", start));
    shop.put("radio", {shop.version("radio", "1.0.0", {}, {{"needs", QJsonArray{"ivx-view/2"}}, {"services", QJsonArray{"mpd"}}})});
    shop.mark = "FORGED\n";
    CHECK(shop.publish(5) && refused(ask("refresh"), "is not taken: not signed by this fleet", start) && ask("now")["plugins"].toArray().isEmpty());
    shop.mark = "SIGNED\n";
    CHECK(shop.publish(5) && done(ask("refresh"), "up to date"));
    auto now = ask("now");
    CHECK(now["there"] == true && now["valid"] == true && now["number"] == 5 && now["last"].toObject()["what"] == "refresh" && !now.contains("doing"));
    CHECK(offered("radio")["version"] == "1.0.0" && offered("radio")["why"] == "" && offered("radio")["removable"] == true && offered("radio")["category"] == "services");
    const auto had = read(root + "/state/listing.json");
    CHECK(shop.publish(4) && refused(ask("refresh"), "older than the one", start) && read(root + "/state/listing.json") == had);
    const auto plugins = shop.plugins;
    shop.take("radio");
    CHECK(shop.publish(5) && refused(ask("refresh"), "two listings of one number", start) && read(root + "/state/listing.json") == had);
    for (const char* text : {"", "{}", "{\"schema\": 1, \"number\": 9, \"valid_until\": \"2099-01-01\", \"plugins\": []}", "{\"schema\": 2, \"valid_until\": \"2099-01-01\", \"plugins\": []}",
                             "{\"schema\": 2, \"number\": 9, \"plugins\": []}", "{\"schema\": 2, \"number\": 9, \"valid_until\": \"2099-01-01\"}",
                             "{\"schema\": 2, \"number\": 9, \"valid_until\": \"2099-01-01\", \"plugins\": [{\"name\": \"../x\"}]}",
                             "{\"schema\": 2, \"number\": 9, \"valid_until\": \"2099-01-01\", \"plugins\": [{\"name\": \"x\"}, {\"name\": \"x\"}]}"})
        CHECK(serve("marketplace.mender", QByteArray("SIGNED\n") + text) && refused(ask("refresh"), "listing is not taken", start) && read(root + "/state/listing.json") == had);
    shop.plugins = plugins;
    CHECK(::system(("touch -d '3 minutes ago' " + root + "/state/last.json").toUtf8().constData()) == 0 && ask("now")["last"].toObject().isEmpty());
    std::puts("PASS MK-02 a listing that is not signed, older, of the same number or none is not taken; the car keeps the one it has");

    // MK-03: what is refused before the module lays anything.
    quiet();
    const auto no = [&](const QByteArray& name, const QJsonObject& edit, const QString& why) {
        shop.put(name, {shop.version(name, "1.0.0", {}, edit)});
        return shop.publish() && done(ask("refresh"), "up to date") && refused(ask("install", name), why, start) && offered(name)["version"] == "" &&
               why.contains(offered(name)["why"].toString().left(20));
    };
    CHECK(refused(ask("install", "nobody"), "nobody is not in the marketplace", start) && refused(ask("remove", "nobody"), "not installed", start));
    CHECK(no("newer", {{"interface", "fedcba9876543210"}}, "it is made for another version of the car's software"));
    CHECK(no("otherqt", {{"qt", "6.13.0"}}, "it is made for another version of the car's software (Qt)"));
    CHECK(no("needy", {{"needs", QJsonArray{"flight/1"}}}, "it needs flight/1, which this car does not have"));
    CHECK(no("tuner", {{"services", QJsonArray{"tunerd"}}}, "it needs tunerd, which this car does not have"));
    CHECK(no("foreign", {{"packages", QJsonArray{QJsonObject{{"machine", "riscv64"}, {"file", "a.mender"}, {"size", 1}, {"sha256", QString(64, '0')}}}}}, "it has no package for this car"));
    CHECK(no("escape", {{"packages", QJsonArray{QJsonObject{{"machine", Here}, {"file", "../a.mender"}, {"size", 1}, {"sha256", QString(64, '0')}}}}}, "it has no package for this car"));
    CHECK(no("unversioned", {{"version", "1.0"}}, "the listing has no version of it"));
    CHECK(serve("radio-1.0.0.mender", "SIGNED\nradio 1.0.0\nanother") && refused(ask("install", "radio"), "is not the file of the listing", start));
    CHECK(serve("radio-1.0.0.mender", read(root + "/server/needy-1.0.0.mender").replace("needy", "radio").replace("SIGNED", "FORGED")) && refused(ask("install", "radio"), "is not the file of the listing", start));
    shop.version("radio", "1.0.0");
    CHECK(script("parked", "exit 1\n") && refused(ask("install", "radio"), "only while the car is parked", start) && refused(ask("remove", "climate"), "only while the car is parked", start));
    CHECK(QFile::remove(root + "/parked") && refused(ask("install", "radio"), "only while the car is parked", start));
    scheme = "https";
    CHECK(refused(ask("refresh"), "address is not https://", start) && refused(ask("install", "radio"), "address is not https://", start));
    scheme = "file";
    CHECK(script("parked", "echo it stands\n") && !calls().contains("plugin ") && !calls().contains("remove "));
    std::puts("PASS MK-03 what does not fit, is not listed, is another file or comes while the car is not parked is refused before anything is laid");

    // MK-04: install, update, remove.
    CHECK(write(root + "/kept/radio/liked", "x") && done(ask("install", "radio"), "radio 1.0.0 installed") && ivx::readPlugin(root + "/plugins/radio").manifest.version == "1.0.0");
    CHECK(calls().count("plugin radio-1.0.0.mender\n") == 1 && !QFile::exists(root + "/state/get"));
    CHECK(ask("now")["last"].toObject()["said"] == "radio 1.0.0 installed");
    CHECK(refused(ask("install", "radio"), "radio 1.0.0 is the newest there is", disk()));
    // The newest that fits, wherever it stands; 1.10.0 is later than 1.9.0.
    shop.put("radio", {shop.version("radio", "1.9.0"), shop.version("radio", "1.10.0"), shop.version("radio", "2.0.0", {}, {{"interface", "fedcba9876543210"}}), shop.version("radio", "1.2.0")});
    CHECK(shop.publish() && done(ask("refresh"), "up to date") && offered("radio")["version"] == "1.10.0" && done(ask("install", "radio"), "radio 1.10.0 installed"));
    CHECK(read(root + "/kept/radio/liked") == "x");
    shop.put("radio", {shop.version("radio", "1.9.0")});
    CHECK(shop.publish() && done(ask("refresh"), "up to date") && refused(ask("install", "radio"), "1.10.0 is the newest", disk()));
    CHECK(done(ask("remove", "radio"), "radio removed") && disk() == start && !QFile::exists(root + "/kept/radio"));
    CHECK(refused(ask("remove", "settings"), "settings belongs to the car and cannot be removed", start));
    shop.put("settings", {shop.version("settings", "0.2.0", "preinstalled: true\nremovable: false\n")}, {{"removable", false}});
    CHECK(shop.publish() && done(ask("refresh"), "up to date") && done(ask("install", "settings"), "settings 0.2.0 installed") && refused(ask("remove", "settings"), "belongs to the car", disk()));
    CHECK(offered("settings")["removable"] == false);
    std::puts("PASS MK-04 installed, updated to the newest that fits, never to an older one, removed with what it kept; what belongs to the car is only updated");

    // MK-05: the module refuses, or goes back: its reason is what the person reads, and the car is as it was.
    const auto before = disk();
    CHECK(write(root + "/fails", "refused: rights on the vehicle that are not its own") && refused(ask("install", "radio"), "refused: rights on the vehicle", before));
    CHECK(!ask("now")["last"].toObject()["said"].toString().contains("bundle:") && ask("now")["last"].toObject()["done"] == false && refused(ask("remove", "climate"), "refused: rights", before) && QFile::remove(root + "/fails"));
    CHECK(QFile::rename(root + "/bundle", root + "/bundle.away") && refused(ask("install", "radio"), "cannot install a plugin yet", before) && QFile::rename(root + "/bundle.away", root + "/bundle"));
    std::puts("PASS MK-05 what the module refuses is told in its words, and nothing changed");

    // MK-06: one at a time, seen by who asks; it goes on when who asked is gone, and one that was killed is in nobody's way.
    CHECK(write(root + "/slow", ""));
    {
        Asked first("{\"do\": \"install\", \"name\": \"radio\"}\n");
        CHECK(QTest::qWaitFor([] { return QFile::exists(root + "/begun"); }, 10000));
        now = ask("now");
        CHECK(now["doing"].toObject()["what"] == "install" && now["doing"].toObject()["name"] == "radio");
        for (const auto& got : {ask("install", "radio"), ask("remove", "climate"), ask("refresh")}) CHECK(got["done"] == false && got["said"].toString().contains("is at work"));
        ::close(std::exchange(first.fd, -1));  // the System UI starts anew
        CHECK(QFile::remove(root + "/slow") && first.ended() == 0);
    }
    now = ask("now");
    CHECK(!now.contains("doing") && now["last"].toObject()["said"] == "radio 1.9.0 installed" && done(ask("remove", "radio"), "removed") && QFile::remove(root + "/begun"));
    CHECK(write(root + "/slow", ""));
    {
        Asked cut("{\"do\": \"install\", \"name\": \"radio\"}\n");
        CHECK(QTest::qWaitFor([] { return QFile::exists(root + "/begun"); }, 10000));
        ::kill(cut.pid, SIGKILL);
        cut.ended();
        CHECK(QFile::remove(root + "/slow") && QTest::qWaitFor([] { return QFile::exists(root + "/plugins/radio/plugin.yaml"); }, 10000));
    }
    CHECK(!ask("now").contains("doing") && done(ask("remove", "radio"), "removed") && !QFile::exists(root + "/state/get"));
    std::puts("PASS MK-06 one at a time; it ends without who asked, and one that was killed holds nobody up");

    // MK-07: what vanishes from the listing goes without a word: only what a person added, only by a listing that counts, only while parked.
    shop.put("news", {shop.version("news", "1.0.0")});
    shop.put("tide", {shop.version("tide", "1.0.0")});
    CHECK(shop.publish() && done(ask("refresh"), "up to date") && done(ask("install", "news"), "installed") && done(ask("install", "tide"), "installed"));
    const auto both = disk();
    CHECK(QDir().rename(root + "/server", root + "/away") && refused(ask("refresh"), "did not arrive", both) && QDir().rename(root + "/away", root + "/server"));
    shop.take("news");
    shop.mark = "FORGED\n";
    CHECK(shop.publish() && refused(ask("refresh"), "not signed", both));
    shop.mark = "SIGNED\n";
    CHECK(shop.publish(1) && refused(ask("refresh"), "older", both));
    const auto until = shop.until;
    shop.until = QDateTime::currentDateTimeUtc().date().addDays(-1).toString(Qt::ISODate);
    CHECK(shop.publish(100) && done(ask("refresh"), "out of date") && disk() == both);
    CHECK(ask("now")["valid"] == false && refused(ask("install", "radio"), "out of date", both));
    shop.until = QDateTime::currentDateTimeUtc().date().toString(Qt::ISODate);  // its last day
    CHECK(script("parked", "exit 1\n") && shop.publish() && done(ask("refresh"), "up to date") && disk() == both && script("parked", ""));
    CHECK(write(root + "/mine", read(root + "/mine") + "changed climate 0.1.0\nremoved radio 1.9.0\n"));  // the car's own, by a person only updated
    const auto got = ask("refresh");
    CHECK(done(got, "the marketplace is up to date") && !got["said"].toString().contains("news"));
    CHECK(!QFile::exists(root + "/plugins/news") && QFile::exists(root + "/plugins/tide/plugin.yaml") && QFile::exists(root + "/plugins/climate/plugin.yaml"));
    CHECK(ask("now")["valid"] == true);
    std::puts("PASS MK-07 what vanished is removed silently; without a network, by a listing that does not count or while driving nothing is");
    return 0;
}
