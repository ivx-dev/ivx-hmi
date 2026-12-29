// ivx-plugind (market/README.md), asked as the System UI asks it, over a socket. A shell script stands in for ivx-bundle: it takes for
// signed what begins with the line SIGNED, and lays a plugin's folder. The server is a folder, and from MK-08 an https server of
// this test's, which serves that folder and sends on what it is told to.
#include "../plugin/Support.h"
#include "Plugin.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDirIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslKey>
#include <QSslServer>
#include <QSslSocket>
#include <QThread>
#include <QTimeZone>
#include <atomic>
#include <map>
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
static QJsonObject source(const QByteArray& server) { return Asked("{\"do\": \"source\", \"server\": \"" + server + "\"}\n").answer(); }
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

// The folder by https, in a thread of its own: the test waits for the program in a read. A path in `moves` is sent on to its address, with
// a few bytes of its own that are no part of the file.
struct Web : QThread {
    QSslConfiguration tls;
    QMutex mutex;
    std::map<QByteArray, QByteArray> moves;
    QByteArrayList asked;  // HOST PATH
    std::atomic<int> port{0};
    void move(const QByteArray& path, const QByteArray& to) {
        const QMutexLocker lock(&mutex);
        moves[path] = to;
    }
    int times(const QByteArray& line) {
        const QMutexLocker lock(&mutex);
        return int(asked.count(line));
    }
    bool was(const QByteArray& line) { return times(line) > 0; }
    void run() override {
        QSslServer server;
        server.setSslConfiguration(tls);
        QObject::connect(&server, &QTcpServer::pendingConnectionAvailable, &server, [&] {
            while (auto* one = server.nextPendingConnection()) {
                const auto answer = [this, one] {
                    if (!one->peek(65536).contains("\r\n\r\n")) return;
                    const auto in = one->readAll();
                    const auto path = in.split(' ').value(1);
                    const auto host = in.mid(in.indexOf("\r\nHost: ") + 8);
                    const QMutexLocker lock(&mutex);
                    asked << host.left(host.indexOf(':')) + " " + path;
                    const auto to = moves.find(path);
                    QFile file(root + "/server" + path.split('?')[0]);
                    if (to != moves.end()) one->write("HTTP/1.1 302 Found\r\nLocation: " + to->second + "\r\nContent-Length: 5\r\nConnection: close\r\n\r\nmoved");
                    else if (path.contains("..") || !file.open(QIODevice::ReadOnly)) one->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                    else {
                        const auto body = file.readAll();
                        one->write("HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
                    }
                    one->disconnectFromHost();
                };
                QObject::connect(one, &QTcpSocket::readyRead, one, answer);
                QObject::connect(one, &QTcpSocket::disconnected, one, &QObject::deleteLater);
                answer();
            }
        });
        port = server.listen(QHostAddress::LocalHost) ? server.serverPort() : -1;
        if (port > 0) exec();
    }
};

static const char* const Here =
#if defined(__aarch64__)
    "aarch64";
#else
    "x86_64";
#endif

struct Shop {
    QString at;  // its folder below the server's
    QJsonArray plugins;
    int number = 0, schema = 2;
    QJsonValue hosts;  // schema 3: none, when it is not an array
    QString until = QDateTime::currentDateTimeUtc().date().addDays(365).toString(Qt::ISODate);
    QByteArray mark = "SIGNED\n", packed = "SIGNED\n";  // of the listing; of a package
    QJsonObject version(const QByteArray& name, const QByteArray& v, const QByteArray& flags = {}, const QJsonObject& edit = {}) {
        const QByteArray bytes = packed + name + " " + v + "\nname: " + name + "\nversion: " + v + "\ntargets: [ivx]\n" + flags;
        const auto file = QString::fromUtf8(name + "-" + v + ".mender");
        if (!serve(at + file, bytes)) qFatal("no server");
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
        QJsonObject listing{{"schema", schema}, {"number", number}, {"valid_until", until}, {"plugins", plugins}};
        if (hosts.isArray()) listing["hosts"] = hosts;
        return serve(at + "marketplace.mender", mark + QJsonDocument(listing).toJson(QJsonDocument::Compact));
    }
};
// One version whose package is at `url` (schema 3), with the bytes that were served beside the listing, and these nowhere else.
static QJsonObject addressed(Shop& shop, const QByteArray& name, const QByteArray& url, const QJsonObject& edit = {}) {
    auto v = shop.version(name, "1.0.0", {}, edit);
    auto packages = v["packages"].toArray();
    auto p = packages[0].toObject();
    p["url"] = QString::fromUtf8(url);
    packages[0] = p;
    v["packages"] = packages;
    return v;
}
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
    CHECK(argc == 3);  // ivx-plugind, and the same without the development door
    tool = argv[1];
    const QString closed = argv[2];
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
        "on | off) echo \"$2\" > $R/turned-$1 ;;\n"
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
    CHECK(no("younger", {{"keys", QJsonArray{"system.address_families", "system.lanes"}}}, "it needs a newer version of the car's software (system.lanes)"));
    CHECK(no("unsystem", {{"keys", QJsonArray{"view.lanes"}}}, "it needs a newer version of the car's software (view.lanes)"));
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
    shop.put("known", {shop.version("known", "1.0.0", {}, {{"keys", QJsonArray{"system.address_families", "system.units"}}})});
    CHECK(shop.publish() && done(ask("refresh"), "up to date") && offered("known")["version"] == "1.0.0" && offered("known")["why"] == "");
    shop.take("known");
    // A person is files alone: one package for every car, whatever its interface, Qt and machine. Another plugin is never offered so.
    const auto files = [&](const QByteArray& name, const char* machine, const QStringList& without) {
        auto v = shop.version(name, "1.0.0", "id: 7\nkind: persona\nprovides: {persona: elio}\n");
        auto package = v["packages"].toArray()[0].toObject();
        package["machine"] = machine;
        v["packages"] = QJsonArray{package};
        for (const auto& key : without) v.remove(key);
        shop.put(name, {v});
        return shop.publish() && done(ask("refresh"), "up to date");
    };
    CHECK(files("persona-elio", "any", {"interface", "qt"}) && done(ask("install", "persona-elio"), "persona-elio 1.0.0 installed") && done(ask("remove", "persona-elio"), "removed"));
    CHECK(files("persona-elio", "any", {}) && offered("persona-elio")["why"] == "it has no package for this car");
    CHECK(files("persona-elio", "any", {"qt"}) && offered("persona-elio")["version"] == "");
    CHECK(files("persona-elio", "any", {"interface"}) && offered("persona-elio")["version"] == "");
    CHECK(files("persona-elio", Here, {"interface", "qt"}) && offered("persona-elio")["why"] == "it has no package for this car");
    // A small picture in the listing is told before anything is installed; what is none is left out, and stops nothing.
    QByteArray picture = "RIFF....WEBPVP8X....";
    for (int one : {0, 0, 0, 0, 127, 0, 0, 127, 0, 0}) picture += char(one);
    const auto pictured = [&](const QByteArray& bytes) {
        shop.put("persona-elio", {shop.version("persona-elio", "1.0.0")}, {{"avatar", QString::fromLatin1(bytes.toBase64())}});
        return shop.publish() && done(ask("refresh"), "up to date") && offered("persona-elio")["version"] == "1.0.0" ? offered("persona-elio") : QJsonObject{{"avatar", "not offered"}};
    };
    CHECK(QByteArray::fromBase64(pictured(picture)["avatar"].toString().toLatin1()) == picture && !pictured("no picture").contains("avatar"));
    const auto titled = [&](const QJsonValue& title) {
        shop.put("persona-elio", {shop.version("persona-elio", "1.0.0")}, {{"title", title}});
        return shop.publish() && done(ask("refresh"), "up to date") && offered("persona-elio")["version"] == "1.0.0" ? offered("persona-elio")["title"].toString("none") : "not offered";
    };
    CHECK(titled("Elio") == "Elio" && titled(7) == "none" && titled(QString(13, 'a')) == "none");
    shop.take("persona-elio");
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

    // MK-11: switched off and on, which is no change of what is installed.
    const auto stands = disk();
    CHECK(script("parked", "exit 1\n") && quiet() && done(ask("off", "climate"), "climate is switched off") && read(root + "/turned-off") == "climate\n" && calls() == "off climate\n");
    CHECK(ask("now")["last"].toObject()["what"] == "off" && ask("now")["last"].toObject()["name"] == "climate" && !ask("now").contains("doing"));
    CHECK(quiet() && done(ask("on", "climate"), "climate is switched on") && read(root + "/turned-on") == "climate\n" && calls() == "on climate\n" && disk() == stands && script("parked", "echo it stands\n") && quiet());
    for (const char* what : {"on", "off"})
        CHECK(refused(ask(what, "settings"), "settings belongs to the car and cannot be switched off", stands) && refused(ask(what, "nobody"), "nobody is not installed", stands) &&
              refused(ask(what, "../climate"), "that is no plugin's name", stands) && refused(ask(what), "that is no request", stands));
    CHECK(calls().isEmpty() && write(root + "/fails", "the System UI does not let it go") && refused(ask("off", "climate"), "the System UI does not let it go", stands) && QFile::remove(root + "/fails"));
    std::puts("PASS MK-11 a plugin is switched off and on also while the car drives; what belongs to the car is not, nor what is not there; the module's reason is told");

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
        for (const auto& got : {ask("install", "radio"), ask("remove", "climate"), ask("refresh"), ask("off", "radio"), ask("on", "climate")}) CHECK(got["done"] == false && got["said"].toString().contains("is at work"));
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

    // MK-08: schema 3, a package by its full address; and the one redirect, to https://, to a host named, and no second. The server is
    // localhost, GitHub's object store 127.0.0.1, both this test's.
    const auto key = root + "/key.pem", cert = root + "/cert.pem";
    QProcess openssl;
    openssl.start("/usr/bin/openssl", {"req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2", "-subj", "/CN=localhost", "-addext",
                                       "subjectAltName=DNS:localhost,IP:127.0.0.1", "-keyout", key, "-out", cert});
    CHECK(openssl.waitForFinished(30000) && openssl.exitStatus() == QProcess::NormalExit && openssl.exitCode() == 0);
    Web web;
    QFile keys(key);
    CHECK(keys.open(QIODevice::ReadOnly));
    web.tls = QSslConfiguration::defaultConfiguration();
    web.tls.setPrivateKey(QSslKey(&keys, QSsl::Rsa));
    web.tls.setLocalCertificateChain(QSslCertificate::fromPath(cert));
    web.start();
    CHECK(QTest::qWaitFor([&] { return web.port != 0; }, 10000) && web.port > 0);
    const QByteArray port = QByteArray::number(web.port.load()), here = "https://localhost:" + port, store = "https://127.0.0.1:" + port;
    const auto configure = [&](const QByteArray& more = {}) { return write(root + "/config", "{\"server\": \"" + here + "\", \"ca\": \"" + cert.toUtf8() + "\"" + more + "}"); };
    const auto fresh = [&] { return shop.publish() && done(ask("refresh"), "up to date"); };
    scheme = "https";
    CHECK(configure() && fresh());
    // Schema 2 as it was: a package beside the listing, whatever address it has besides.
    shop.put("atlas", {addressed(shop, "atlas", store + "/elsewhere/atlas-1.0.0.mender")});
    CHECK(fresh() && done(ask("install", "atlas"), "atlas 1.0.0 installed") && web.was("localhost /atlas-1.0.0.mender") && !web.was("127.0.0.1 /elsewhere/atlas-1.0.0.mender"));
    // Schema 3: from its address, and not from beside the listing; and only by https://.
    shop.schema = 3;
    shop.put("comet", {addressed(shop, "comet", store + "/assets/comet-1.0.0.mender")});
    CHECK(serve("assets/comet-1.0.0.mender", read(root + "/server/comet-1.0.0.mender")) && QFile::remove(root + "/server/comet-1.0.0.mender"));
    CHECK(fresh() && done(ask("install", "comet"), "comet 1.0.0 installed") && web.was("127.0.0.1 /assets/comet-1.0.0.mender"));
    shop.put("drift", {addressed(shop, "drift", "http://127.0.0.1:" + port + "/drift-1.0.0.mender")});
    CHECK(fresh() && refused(ask("install", "drift"), "it has no package for this car", disk()) && offered("drift")["version"] == "");
    // A release's address on localhost, which sends the car on to `to`; and the bytes in the store.
    const auto moved = [&](const QByteArray& name, const QByteArray& to) {
        shop.put(name, {addressed(shop, name, here + "/releases/" + name + "-1.0.0.mender")});
        web.move("/releases/" + name + "-1.0.0.mender", to);
        return fresh();
    };
    const auto stored = [&](const QByteArray& name, const QByteArray& bytes = {}) {
        return serve("store/" + name, bytes.isEmpty() ? read(root + "/server/" + name + "-1.0.0.mender") : bytes);
    };
    shop.hosts = QJsonArray{"127.0.0.1"};
    CHECK(moved("dune", store + "/store/dune?signature=x") && stored("dune") && done(ask("install", "dune"), "dune 1.0.0 installed"));
    CHECK(web.was("localhost /releases/dune-1.0.0.mender") && web.was("127.0.0.1 /store/dune?signature=x"));
    // The hosts of the car's own file count as the listing's; with none, no redirect is followed.
    shop.hosts = QJsonValue();
    CHECK(moved("ember", store + "/store/ember") && stored("ember") && refused(ask("install", "ember"), "ember-1.0.0.mender did not arrive: HTTP 302", disk()));
    CHECK(configure(", \"hosts\": [\"127.0.0.1\"]") && done(ask("install", "ember"), "ember 1.0.0 installed") && configure());
    shop.hosts = QJsonArray{"127.0.0.1"};
    CHECK(moved("fjord", here + "/store/fjord") && stored("fjord") && refused(ask("install", "fjord"), "fjord-1.0.0.mender is sent to localhost, which the marketplace does not name", disk()));
    web.move("/releases/fjord-1.0.0.mender", "https://unlisted.example/fjord");
    CHECK(refused(ask("install", "fjord"), "is sent to unlisted.example, which the marketplace does not name", disk()));
    web.move("/releases/fjord-1.0.0.mender", "http://127.0.0.1:" + port + "/store/fjord");
    CHECK(refused(ask("install", "fjord"), "is sent elsewhere, and not by https://", disk()));
    web.move("/releases/fjord-1.0.0.mender", store + "/hop/fjord");
    web.move("/hop/fjord", store + "/store/fjord");
    CHECK(refused(ask("install", "fjord"), "is sent on a second time", disk()));
    web.move("/releases/fjord-1.0.0.mender", store + "/store/fjord");
    const auto bytes = read(root + "/server/fjord-1.0.0.mender");
    CHECK(stored("fjord", QByteArray(bytes).replace("fjord 1.0.0", "fjord 1.0.1")) && refused(ask("install", "fjord"), "is not the file of the listing", disk()));
    CHECK(stored("fjord", bytes + "x") && refused(ask("install", "fjord"), "is larger than the listing says", disk()));
    CHECK(stored("fjord") && done(ask("install", "fjord"), "fjord 1.0.0 installed"));
    // What is no host's name is no listing.
    const auto taken = read(root + "/state/listing.json");
    shop.hosts = QJsonArray{"objects.githubusercontent.com/x"};
    CHECK(shop.publish() && refused(ask("refresh"), "a host that it names is not a host's name", disk()) && read(root + "/state/listing.json") == taken);
    shop.hosts = QJsonArray{"127.0.0.1"};
    CHECK(fresh());
    std::puts("PASS MK-08 schema 3 takes a package from its address; one redirect to https:// and a host named; another scheme, host, a second, more bytes or another file are refused");

    // MK-09: the development door, a second marketplace: every check of the car's own, both asked, the higher version of the two.
    Shop lab;
    lab.at = "lab/";
    lab.put("flare", {lab.version("flare", "1.0.0")});
    lab.put("atlas", {lab.version("atlas", "2.0.0")});
    lab.put("comet", {lab.version("comet", "0.9.0")});
    CHECK(lab.publish());
    const QByteArray door = store + "/lab";
    CHECK(ask("now")["source"].toObject() == QJsonObject({{"server", ""}, {"number", 0}, {"valid", false}}));  // the door, and nobody in it
    CHECK(done(source(door + "/"), QString::fromUtf8("the second marketplace is " + door + ":")) && ask("now")["source"].toObject()["server"] == QString::fromUtf8(door));
    CHECK(offered("flare").isEmpty() && fresh() && web.was("127.0.0.1 /lab/marketplace.mender"));
    CHECK(offered("flare")["version"] == "1.0.0" && offered("atlas")["version"] == "2.0.0" && offered("comet")["version"] == "1.0.0");
    now = ask("now");
    CHECK(now["source"].toObject()["number"] == 1 && now["source"].toObject()["valid"] == true && now["number"] == shop.number);
    CHECK(done(ask("install", "atlas"), "atlas 2.0.0 installed") && web.was("127.0.0.1 /lab/atlas-2.0.0.mender") && done(ask("install", "flare"), "flare 1.0.0 installed"));
    CHECK(fresh() && QFile::exists(root + "/plugins/flare/plugin.yaml"));  // what the second has stays
    lab.mark = "FORGED\n";
    CHECK(lab.publish() && refused(ask("refresh"), "the second marketplace's listing is not taken: not signed by this fleet", disk()));
    lab.mark = "SIGNED\n";
    CHECK(lab.publish(3) && done(ask("refresh"), "up to date") && lab.publish(2) && refused(ask("refresh"), "the second marketplace's listing is older than the one", disk()));
    lab.packed = "FORGED\n";
    lab.put("gale", {lab.version("gale", "1.0.0")});
    lab.packed = "SIGNED\n";
    CHECK(lab.publish(4) && done(ask("refresh"), "up to date") && offered("gale")["version"] == "1.0.0" && refused(ask("install", "gale"), "not signed by this fleet", disk()));
    const auto kept = read(root + "/state/source.json");
    for (const char* no : {"http://203.0.113.7/lab", "http://lab.example/lab", "ftp://10.11.12.13/lab", "https://", "https://a@127.0.0.1/lab", "lab"})
        CHECK(refused(source(no), "a second marketplace's address is https://, or http:// to an address of a private network", disk()) && read(root + "/state/source.json") == kept);
    CHECK(done(source("http://10.11.12.13:8080/lab"), "the second marketplace is http://10.11.12.13:8080/lab:") && !QFile::exists(root + "/state/source-listing.json"));
    CHECK(offered("gale").isEmpty() && done(source(door), "the second marketplace is") && fresh() && offered("gale")["version"] == "1.0.0");
    CHECK(done(source(""), "the second marketplace is gone") && ask("now")["source"].toObject()["server"] == "" && !QFile::exists(root + "/state/source.json") && !QFile::exists(root + "/state/source-listing.json"));
    CHECK(offered("gale").isEmpty() && fresh() && !QFile::exists(root + "/plugins/flare") && QFile::exists(root + "/plugins/atlas/plugin.yaml"));
    std::puts("PASS MK-09 a second marketplace: added and removed, https:// or http:// to a private network, checked as the car's own, merged by the higher version");

    // MK-10: built without the door, as every car will be: no request, and what was kept is not read.
    CHECK(write(root + "/state/source.json", "{\"server\": \"" + door + "\"}") && write(root + "/state/source-listing.json", read(root + "/server/lab/marketplace.mender").mid(7)));
    CHECK(offered("gale")["version"] == "1.0.0");  // the open one reads it
    const auto opened = tool;
    tool = closed;
    CHECK(refused(source(door), "that is no request", disk()) && refused(source(""), "that is no request", disk()));
    now = ask("now");
    const auto asked = web.times("127.0.0.1 /lab/marketplace.mender");
    CHECK(now["there"] == true && !now.contains("source") && offered("gale").isEmpty() && offered("atlas")["version"] == "1.0.0");
    CHECK(fresh() && web.times("127.0.0.1 /lab/marketplace.mender") == asked);
    tool = opened;
    std::puts("PASS MK-10 without the build switch a second marketplace is no request, and none is read");
    web.quit();
    web.wait();
    return 0;
}
