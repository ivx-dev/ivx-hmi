// ivx-plugind (market/README.md), asked as the System UI asks it, over a socket. A shell script stands in for ivx-bundle: it takes for
// signed what begins with the line SIGNED, and lays a plugin's folder. Another stands in for the helper that asks the ground station; without
// it the car goes on with the signed listing. The server is a folder, and from MK-08 an https server of this test's, which serves that folder, sends on
// what it is told to, and breaks off as a road does.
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
static QByteArrayList kind;         // --assets KIND, as the socket of a part that loads such assets itself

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
        for (const char* at : {"config", "state", "plugins", "platform", "services", "interface", "kept", "bundle", "parked", "station"}) words << QByteArray("--") + at << (root + "/" + at).toUtf8();
        words << "--scheme" << scheme << kind;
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

// The folder by https, in a thread of its own: the test waits for the program in a read. A path in `moves` is sent on to its address, with
// a few bytes of its own that are no part of the file.
struct Web : QThread {
    QSslConfiguration tls;
    QMutex mutex;
    std::map<QByteArray, QByteArray> moves;
    std::map<QByteArray, int> breaks;  // a whole path: how many bytes come before it breaks off; -1: 403, as a link that has run out
    QByteArrayList asked;  // HOST PATH, and of a part its RANGE
    std::atomic<int> port{0};
    void move(const QByteArray& path, const QByteArray& to) {
        const QMutexLocker lock(&mutex);
        moves[path] = to;
    }
    void cut(const QByteArray& path, int after) {
        const QMutexLocker lock(&mutex);
        breaks[path] = after;
    }
    bool was(const QByteArray& line) {
        const QMutexLocker lock(&mutex);
        return asked.contains(line);
    }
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
                    const auto range = in.indexOf("\r\nRange: bytes=");
                    const auto from = range < 0 ? 0 : in.mid(range + 15, in.indexOf('-', range) - range - 15).toInt();
                    asked << host.left(host.indexOf(':')) + " " + path + (from ? " " + QByteArray::number(from) : "");
                    const auto to = moves.find(path);
                    QFile file(root + "/server" + path.split('?')[0]);
                    if (to != moves.end()) one->write("HTTP/1.1 302 Found\r\nLocation: " + to->second + "\r\nContent-Length: 5\r\nConnection: close\r\n\r\nmoved");
                    else if (path.contains("..") || !file.open(QIODevice::ReadOnly)) one->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                    else {
                        const auto body = file.readAll().mid(from);
                        const auto end = breaks.find(path);
                        if (end != breaks.end() && end->second < 0) one->write("HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                        else one->write((from ? "HTTP/1.1 206 Partial Content\r\nContent-Length: " : "HTTP/1.1 200 OK\r\nContent-Length: ") + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + (end != breaks.end() ? body.left(end->second) : body));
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
    QJsonArray plugins;
    int number = 0, schema = 2;
    QJsonValue hosts;  // schema 3: none, when it is not an array
    QString until = QDateTime::currentDateTimeUtc().date().addDays(365).toString(Qt::ISODate);
    QByteArray mark = "SIGNED\n";  // of the listing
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
        QJsonObject listing{{"schema", schema}, {"number", number}, {"valid_until", until}, {"plugins", plugins}};
        if (hosts.isArray()) listing["hosts"] = hosts;
        return serve("marketplace.mender", mark + QJsonDocument(listing).toJson(QJsonDocument::Compact));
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
// What the depot offers this car (theia-depot, docs/depot.md), with the bytes in the store.
struct Depot {
    QJsonArray assets;
    static QJsonObject asset(const QByteArray& name, const QByteArray& v, const QJsonObject& edit = {}, const QJsonObject& about = {}, const QByteArray& flags = {}) {
        const QByteArray bytes = "SIGNED\n" + name + " " + v + "\nname: " + name + "\nversion: " + v + "\ntargets: [ivx]\n" + flags;
        const auto file = QString::fromUtf8("ivx-plugin-" + name + "-" + v + "." + Here + ".mender");
        if (!serve("blob/" + file, bytes)) qFatal("no server");
        QJsonObject is{{"description", "what it is"}, {"category", "services"}, {"removable", true}, {"needs", QJsonArray()}, {"services", QJsonArray()}, {"interface", "0123456789abcdef"}, {"qt", "6.12.0"}};
        for (const auto& key : about.keys()) is[key] = about[key];
        QJsonObject out{{"schema", 1}, {"fleet", "f-1"}, {"kind", "plugin"}, {"name", QString::fromUtf8(name)}, {"version", QString::fromUtf8(v)}, {"machine", Here}, {"about", is}, {"blob", QJsonValue()},
                        {"signed", QJsonObject{{"file", file}, {"artifact", QString::fromUtf8("ivx-plugin-" + name + "-" + v)}, {"size", bytes.size()}, {"sha256", QString::fromLatin1(sum(bytes))}}},
                        {"state", "released"}, {"remove", false}, {"stored_at", "2026-12-30T10:00:00Z"}};
        for (const auto& key : edit.keys()) out[key] = edit[key];
        return out;
    }
    bool says(const QByteArray& answer) const { return write(root + "/catalog", answer); }
    bool says() const { return says("200\n" + QJsonDocument(QJsonObject{{"schema", 1}, {"kind", "plugin"}, {"assets", assets}}).toJson(QJsonDocument::Compact)); }
    bool puts(const QJsonArray& all) { return assets = all, says(); }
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
        "plugin) asked=\"$3 $4\"; set -- $(sed -n 2p \"$2\") \"$2\"\n"
        "  [ \"$asked\" = ' ' ] || [ \"$asked\" = \"$1 $2\" ] || bad \"refused: it is $1 $2, and another was asked for\"\n"
        "  mkdir -p $R/plugins/$1; tail -n +3 \"$3\" > $R/plugins/$1/plugin.yaml\n"
        "  sed -i \"/ $1 /d\" $R/mine; echo \"added $1 $2\" >> $R/mine ;;\n"
        "remove) rm -r $R/plugins/$2; sed -i \"/ $2 /d\" $R/mine ;;\n"
        "mine) cat $R/mine ;;\n"
        "highest) cat $R/highest ;;\n"  // no such file: the word fails, as in an updater that does not know it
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
                             "{\"do\": \"install\", \"name\": \"radio\", \"server\": \"file:///tmp\"}\n", "{\"do\": \"install\", \"name\": [\"radio\"]}\n", "{\"do\": \"sell\", \"name\": \"radio\"}\n",
                             "{\"do\": \"source\", \"server\": \"https://192.0.2.7/lab\"}\n", "{\"do\": \"catalog\"}\n", "{\"do\": \"link\", \"name\": \"radio\", \"version\": \"1.0.0\", \"file\": \"a.mender\"}\n"}) {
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
    shop.put("unversioned", {shop.version("unversioned", "1.0.0", {}, {{"version", "1.0"}})});
    CHECK(shop.publish() && done(ask("refresh"), "up to date") && offered("unversioned").isEmpty() && refused(ask("install", "unversioned"), "is not in the marketplace", start));
    CHECK(serve("radio-1.0.0.mender", "SIGNED\nradio 1.0.0\nanother") && refused(ask("install", "radio"), "came broken: check again", start));
    CHECK(serve("radio-1.0.0.mender", read(root + "/server/needy-1.0.0.mender").replace("needy", "radio").replace("SIGNED", "FORGED")) && refused(ask("install", "radio"), "came broken: check again", start));
    shop.version("radio", "1.0.0");
    CHECK(script("parked", "exit 1\n") && refused(ask("install", "radio"), "only while the car is parked", start) && refused(ask("remove", "climate"), "only while the car is parked", start));
    CHECK(QFile::remove(root + "/parked") && refused(ask("install", "radio"), "only while the car is parked", start));
    scheme = "https";
    CHECK(script("parked", "echo it stands\n") && refused(ask("refresh"), "address is not https://", start) && refused(ask("install", "radio"), "address is not https://", start));
    scheme = "file";
    CHECK(!calls().contains("plugin ") && !calls().contains("remove "));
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

    // MK-07: what is missing in a listing stays; and one that is out of date installs nothing.
    shop.put("news", {shop.version("news", "1.0.0")});
    CHECK(shop.publish() && done(ask("refresh"), "up to date") && done(ask("install", "news"), "installed"));
    const auto with = disk();
    CHECK(QDir().rename(root + "/server", root + "/away") && refused(ask("refresh"), "did not arrive", with) && QDir().rename(root + "/away", root + "/server"));
    shop.take("news");
    CHECK(shop.publish() && done(ask("refresh"), "up to date") && offered("news").isEmpty() && disk() == with);
    const auto until = shop.until;
    shop.until = QDateTime::currentDateTimeUtc().date().addDays(-1).toString(Qt::ISODate);
    CHECK(shop.publish() && done(ask("refresh"), "out of date") && ask("now")["valid"] == false && refused(ask("install", "radio"), "out of date", with));
    shop.until = QDateTime::currentDateTimeUtc().date().toString(Qt::ISODate);  // its last day
    CHECK(shop.publish() && done(ask("refresh"), "up to date") && ask("now")["valid"] == true && disk() == with);
    shop.until = until;
    std::puts("PASS MK-07 what is missing in a listing stays in the car; one that is out of date installs nothing");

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
    CHECK(stored("fjord", QByteArray(bytes).replace("fjord 1.0.0", "fjord 1.0.1")) && refused(ask("install", "fjord"), "came broken: check again", disk()));
    CHECK(stored("fjord", bytes + "x") && refused(ask("install", "fjord"), "is larger than it should be", disk()));
    CHECK(stored("fjord") && done(ask("install", "fjord"), "fjord 1.0.0 installed"));
    // What is no host's name is no listing.
    const auto taken = read(root + "/state/listing.json");
    shop.hosts = QJsonArray{"objects.githubusercontent.com/x"};
    CHECK(shop.publish() && refused(ask("refresh"), "a host that it names is not a host's name", disk()) && read(root + "/state/listing.json") == taken);
    shop.hosts = QJsonArray{"127.0.0.1"};
    CHECK(fresh());
    std::puts("PASS MK-08 schema 3 takes a package from its address; one redirect to https:// and a host named; another scheme, host, a second, more bytes or another file are refused");

    // MK-09: the change-over. Without a depot the signed listing goes on; when the station has a depot, that alone counts.
    Depot depot;
    CHECK(script("station", "R=" + R + "\nread -r line; echo \"$line\" >> $R/requests; [ ! -e $R/exit ] || exit $(cat $R/exit)\n"
        "case $line in\n"
        "'GET /depot/v1/catalog?kind='*) cat $R/catalog ;;\n"
        "'GET /depot/v1/file/'*) [ ! -e $R/refuses ] || { cat $R/refuses; exit 0; }\n"
        "  n=$(($(cat $R/links 2> $R/null || echo 0) + 1)); echo $n > $R/links; printf '302\\n%s/blob/%s?link=%s\\n' \"$(cat $R/store)\" \"${line##*/}\" $n; [ ! -e $R/pinned ] || echo \"ca $R/cert.pem\" ;;\n"
        "*) exit 6 ;;\nesac\n") && write(root + "/store", here) && write(root + "/pinned", ""));
    const auto asks = [](const QByteArray& line) { return read(root + "/requests").split('\n').contains(line); };
    const auto exits = [](const QByteArray& code) { return code.isEmpty() ? QFile::remove(root + "/exit") : write(root + "/exit", code); };
    const auto Silent = "the ground station doesn't answer", NotSignedIn = "this car is not signed in to its ground station", Unreadable = "the ground station's answer cannot be read";
    CHECK(depot.says("404\n") && fresh() && ask("now")["number"] == shop.number && exits("6") && fresh() && ask("now")["number"] == shop.number && asks("GET /depot/v1/catalog?kind=plugin"));
    // Any other end is no word about a depot: it is told, and the listing that the car has stays what it was.
    const auto fails = [&](const QStringList& before) {
        const std::pair<const char*, const char*> ends[] = {{"3", NotSignedIn}, {"4", Silent}, {"5", "the ground station's certificate is not trusted"}, {"1", Silent}};
        for (const auto& [code, why] : ends)
            if (!exits(code) || !refused(ask("refresh"), why, before)) return false;
        const std::pair<const char*, const char*> says[] = {{"401\n", NotSignedIn}, {"403\n", "the ground station does not serve this car"}, {"503\n", Silent}, {"302\nhttps://192.0.2.7/\n", Silent}, {"", Silent},
            {"200\n", Unreadable}, {"200\n{}", Unreadable}, {"200\n[]", Unreadable}, {"200\n{\"schema\": 2, \"kind\": \"plugin\", \"assets\": []}", Unreadable}, {"200\n{\"schema\": 1, \"kind\": \"map\", \"assets\": []}", Unreadable},
            {"200\n{\"schema\": 1, \"kind\": \"plugin\", \"assets\": {}}", Unreadable}};
        if (!exits({})) return false;
        for (const auto& [text, why] : says)
            if (!depot.says(text) || !refused(ask("refresh"), why, before)) return false;
        return depot.says("200\n" + QByteArray(18 << 20, ' ')) && refused(ask("refresh"), Unreadable, before);
    };
    const auto stood = read(root + "/state/listing.json");
    CHECK(shop.publish() && fails(disk()) && read(root + "/state/listing.json") == stood && ask("now")["number"] == shop.number - 1 && offered("dune")["version"] == "1.0.0");
    CHECK(write(root + "/state/source.json", "{}") && depot.puts({Depot::asset("harbor", "1.0.0")}) && done(ask("refresh"), "the marketplace is up to date"));
    CHECK(!QFile::exists(root + "/state/listing.json") && !QFile::exists(root + "/state/source.json") && offered("harbor")["version"] == "1.0.0" && offered("dune").isEmpty());
    now = ask("now");
    CHECK(now["there"] == true && now["valid"] == true && now["number"] == 0 && now["plugins"].toArray().size() == 1);
    // From now on the listing counts for nothing, whatever the station says; and what it offered last stays.
    CHECK(depot.says("404\n") && refused(ask("refresh"), Silent, disk()) && exits("6") && refused(ask("refresh"), Silent, disk()) && exits({}));
    CHECK(QFile::rename(root + "/station", root + "/station.away") && refused(ask("refresh"), Silent, disk()) && QFile::rename(root + "/station.away", root + "/station"));
    CHECK(fails(disk()) && !QFile::exists(root + "/state/listing.json") && offered("harbor")["version"] == "1.0.0");
    std::puts("PASS MK-09 without a depot the signed listing goes on; once the depot has answered only that counts; what goes wrong is told in one sentence and changes nothing");

    // MK-10: from the depot: the newest that fits, a load that goes on where it broke off, with a new link each time.
    const auto look = [&](const QJsonArray& all) { return depot.puts(all) && done(ask("refresh"), "up to date"); };
    const auto needs = [](const char* what, const QJsonValue& value) { return QJsonObject{{what, value}}; };
    // One that does not fit stands first, and others after those that do.
    CHECK(look({Depot::asset("harbor", "3.0.0", {}, needs("qt", "6.13.0")), Depot::asset("harbor", "1.9.0"), Depot::asset("harbor", "1.10.0", {{"state", "trial"}}), Depot::asset("harbor", "1.11.0", {{"state", "stored"}}), Depot::asset("harbor", "1.12.0", {{"state", "withdrawn"}}),
                Depot::asset("harbor", "2.0.0", {}, needs("interface", "fedcba9876543210")), Depot::asset("harbor", "2.1.0", {}, needs("qt", "6.13.0")), Depot::asset("harbor", "2.2.0", {{"machine", "riscv64"}}),
                Depot::asset("harbor", "2.3.0", {}, needs("needs", QJsonArray{"flight/1"})), Depot::asset("harbor", "2.4.0", {}, needs("services", QJsonArray{"tunerd"})), Depot::asset("harbor", "2.5.0", {}, needs("keys", QJsonArray{"system.lanes"})),
                Depot::asset("island", "1.0.0", {}, needs("needs", QJsonArray{"flight/1"}))}));
    CHECK(offered("harbor")["version"] == "1.10.0" && offered("island")["version"] == "" && offered("island")["why"] == "it needs flight/1, which this car does not have");
    const QByteArray file = QByteArray("ivx-plugin-harbor-1.10.0.") + Here + ".mender", blob = "/blob/" + file;
    const auto links = [] { return read(root + "/links").trimmed().toInt(); };
    web.cut(blob + "?link=1", 20);
    web.cut(blob + "?link=2", -1);
    CHECK(done(ask("install", "harbor"), "harbor 1.10.0 installed") && links() == 3 && asks("GET /depot/v1/file/plugin/harbor/1.10.0/" + QByteArray(Here) + "/" + file));
    CHECK(web.was("localhost " + blob + "?link=1") && web.was("localhost " + blob + "?link=2 20") && web.was("localhost " + blob + "?link=3 20"));
    CHECK(look({Depot::asset("harbor", "1.9.0")}) && refused(ask("install", "harbor"), "1.10.0 is the newest", disk()));
    // What does not come, comes wrong or is longer is not laid.
    CHECK(look({Depot::asset("harbor", "1.10.1")}));
    const QString at = root + "/server/blob/ivx-plugin-harbor-1.10.1." + Here + ".mender";
    const auto whole = read(at);
    const auto none = links();
    CHECK(QFile::remove(at) && refused(ask("install", "harbor"), "it did not come whole from the ground station: try again", disk()) && links() == none + 3);
    CHECK(write(at, QByteArray(whole).replace("1.10.1", "1.10.2")) && refused(ask("install", "harbor"), "harbor 1.10.1 came broken: check again", disk()));
    CHECK(write(at, whole + "x") && refused(ask("install", "harbor"), "is larger than it should be", disk()) && write(at, whole));
    CHECK(QFile::remove(root + "/pinned") && refused(ask("install", "harbor"), "it did not come whole", disk()) && write(root + "/pinned", ""));  // a certificate that nobody knows
    CHECK(write(root + "/store", "http://localhost:" + port) && refused(ask("install", "harbor"), Silent, disk()) && write(root + "/store", here));
    CHECK(write(root + "/refuses", "404\n") && refused(ask("install", "harbor"), "the ground station does not offer it any more: check again", disk()));
    CHECK(write(root + "/refuses", "401\n") && refused(ask("install", "harbor"), NotSignedIn, disk()) && QFile::remove(root + "/refuses"));
    // The whole file that the catalogue says, and signed; but another plugin's, or another version's.
    for (const QByteArray& is : {QByteArray("ferry 1.10.1"), QByteArray("harbor 1.10.0"), QByteArray("harbor 1.10.2")}) {
        const QByteArray name = is.split(' ')[0], version = is.split(' ')[1], bytes = "SIGNED\n" + is + "\nname: " + name + "\nversion: " + version + "\ntargets: [ivx]\n";
        auto its = Depot::asset("harbor", "1.10.1")["signed"].toObject();
        its["size"] = bytes.size();
        its["sha256"] = QString::fromLatin1(sum(bytes));
        CHECK(look({Depot::asset("harbor", "1.10.1", {{"signed", its}})}) && write(at, bytes) && refused(ask("install", "harbor"), "refused: it is " + is + ", and another was asked for", disk()));
    }
    CHECK(look({Depot::asset("harbor", "1.10.1")}) && done(ask("install", "harbor"), "harbor 1.10.1 installed"));
    std::puts("PASS MK-10 of the depot the newest that fits; a load goes on where it broke off, by a new link; another file, a longer one or none is not laid");

    // MK-15: an older one than this car ever ran is not offered, and the updater knows which that was; the same again is.
    const auto Older = "this car had a newer version of it already, and takes no older one";
    const auto offers = [&](const char* version, const char* why) { return offered("harbor")["version"] == version && offered("harbor")["why"] == why; };
    CHECK(write(root + "/highest", "ferry 0.1.0\nharbor 1.10.1\n") && look({Depot::asset("harbor", "1.9.0"), Depot::asset("ferry", "1.0.0")}));
    CHECK(offers("", Older) && offered("ferry")["version"] == "1.0.0" && refused(ask("install", "harbor"), "1.10.1 is the newest", disk()));
    CHECK(done(ask("remove", "harbor"), "removed") && offers("", Older) && refused(ask("install", "harbor"), QString("harbor is not for this car: ") + Older, disk()));
    CHECK(look({Depot::asset("harbor", "1.10.2"), Depot::asset("harbor", "1.9.0")}) && offers("1.10.2", "") && look({Depot::asset("harbor", "2.0.0", {}, needs("qt", "6.13.0")), Depot::asset("harbor", "1.9.0")}) &&
          offers("", "it is made for another version of the car's software (Qt)"));
    // Without the word, or with one that says nothing of it, it is offered: the updater refuses it itself.
    CHECK(look({Depot::asset("harbor", "1.9.0")}) && offers("", Older));
    for (const char* says : {"", "\n", "harbor\n", "harbor 9\n", "harbor 9.0.0 9.0.0\n", "harbor-2 9.0.0\n"}) CHECK(write(root + "/highest", says) && offers("1.9.0", ""));
    CHECK(QFile::remove(root + "/highest") && offers("1.9.0", ""));
    CHECK(write(root + "/highest", "harbor 1.10.1\n") && look({Depot::asset("harbor", "1.10.1")}) && offers("1.10.1", "") && done(ask("install", "harbor"), "harbor 1.10.1 installed") && QFile::remove(root + "/highest"));
    std::puts("PASS MK-15 what is older than this car ever ran is not offered, with the reason; the same again is, and without the updater's word everything");

    // MK-12: withdrawn, with the word that it goes: just that version, that a person added, that may go, while the car stands.
    CHECK(look({Depot::asset("jetty", "1.0.0"), Depot::asset("keeper", "1.0.0", {}, {}, "preinstalled: true\nremovable: false\n"), Depot::asset("lagoon", "1.0.0")}));
    for (const char* name : {"jetty", "keeper", "lagoon"}) CHECK(done(ask("install", name), "installed"));
    const auto gone = [](const QByteArray& name, const QByteArray& version, const QJsonValue& remove = true, const char* machine = Here) {
        return Depot::asset(name, version, {{"state", "withdrawn"}, {"remove", remove}, {"machine", machine}});
    };
    CHECK(write(root + "/mine", read(root + "/mine") + "changed climate 0.1.0\n"));  // the car's own, by a person only updated
    const auto all = disk();
    CHECK(look({}) && disk() == all);  // what is missing stays
    CHECK(look({gone("jetty", "1.0.1"), gone("jetty", "0.9.0"), gone("jetty", "1.0.0", false), gone("jetty", "1.0.0", "true"), gone("jetty", "1.0.0", 1), gone("jetty", "1.0.0", true, "riscv64")}) && disk() == all);
    CHECK(look({Depot::asset("jetty", "1.0.0", {{"remove", true}}), Depot::asset("lagoon", "1.0.0", {{"state", "stored"}, {"remove", true}})}) && disk() == all);
    CHECK(look({gone("keeper", "1.0.0"), gone("climate", "0.1.0"), gone("settings", "0.2.0")}) && disk() == all);
    CHECK(script("parked", "exit 1\n") && look({gone("jetty", "1.0.0")}) && disk() == all && script("parked", "echo it stands\n"));
    CHECK(write(root + "/fails", "an update is being laid") && look({gone("jetty", "1.0.0")}) && disk() == all && QFile::remove(root + "/fails"));
    CHECK(look({gone("jetty", "1.0.0"), gone("lagoon", "1.0.0")}) && !QFile::exists(root + "/plugins/jetty") && !QFile::exists(root + "/plugins/lagoon") && QFile::exists(root + "/plugins/keeper/plugin.yaml") &&
          QFile::exists(root + "/plugins/climate/plugin.yaml") && QFile::exists(root + "/plugins/settings/plugin.yaml") && offered("jetty").isEmpty());
    std::puts("PASS MK-12 withdrawn with the word that it goes: only that version, only what a person added and may go, only while parked; what is missing stays");

    // MK-13: an answer that wants to do harm: what is not as it must be is passed over, and every word is cut to size.
    const auto odd = [&](const QJsonObject& edit) { return Depot::asset("mole", "1.0.0", edit); };
    const auto file_ = [&](const char* key, const QJsonValue& value) {
        auto its = Depot::asset("mole", "1.0.0")["signed"].toObject();
        its[key] = value;
        return odd({{"signed", its}});
    };
    CHECK(look({7, "x", QJsonArray(), QJsonObject(), odd({{"schema", 2}}), odd({{"kind", "map"}}), odd({{"name", "../mole"}}), odd({{"name", "Mole"}}), odd({{"name", 7}}), odd({{"version", "../1"}}), odd({{"version", "1.0"}}),
                odd({{"version", "9999999.0.0"}}), odd({{"state", 1}}), odd({{"state", "free"}}), odd({{"signed", "x"}}), file_("file", "../a.mender"), file_("file", "/etc/passwd"), file_("file", ".mender"), file_("size", 0), file_("size", -5),
                odd({{"machine", "../x"}}), Depot::asset("harbor", "1.10.2")}) && offered("mole").isEmpty() && offered("harbor")["version"] == "1.10.2");
    CHECK(look({file_("size", double(1ll << 31))}) && offered("mole")["why"] == "it has no package for this car" && look({file_("sha256", "x")}) && offered("mole")["version"] == "" && look({odd({{"about", "x"}})}) && offered("mole")["version"] == "");
    CHECK(look({Depot::asset("mole", "1.0.0", {}, {{"description", QString(100000, 'a') + "\n"}, {"category", "a b"}, {"title", QString(500, 'b')}, {"avatar", "xx"}, {"removable", "no"}, {"keys", 7}})}));
    CHECK(offered("mole") == QJsonObject({{"name", "mole"}, {"category", ""}, {"about", QString(199, 'a')}, {"removable", true}, {"version", "1.0.0"}, {"why", ""}}));
    CHECK(look({Depot::asset("mole", "1.0.0", {}, {{"needs", QJsonArray{QString(5000, 'c')}}, {"description", " two \n\t lines "}, {"category", "services/news"}})}));
    CHECK(offered("mole")["why"].toString().size() == 199 && offered("mole")["about"] == "two lines" && offered("mole")["category"] == "services/news");
    QJsonArray many;
    for (int i = 0; i < 1200; ++i) many.append(Depot::asset("mole-" + QByteArray::number(i), "1.0.0"));
    CHECK(look(many) && ask("now")["plugins"].toArray().size() == 100 && look({Depot::asset("harbor", "1.10.2")}));
    std::puts("PASS MK-13 a hostile answer: no path, no other kind, no odd number; words are cut to size, and so is the list");

    // MK-14: the depot's maps, for Navigation's own user: a catalogue and links, and nothing of the plugins; and the shell's user gets neither (MK-01).
    kind = {"--assets", "map"};
    const auto map = [](const QByteArray& name, const QJsonObject& edit = {}) {
        return Depot::asset(name, "2026-12-24", [&] { QJsonObject all{{"kind", "map"}, {"machine", "any"}}; for (const auto& key : edit.keys()) all[key] = edit[key]; return all; }());
    };
    const auto maps = [&](const QJsonArray& all) { return depot.says("200\n" + QJsonDocument(QJsonObject{{"schema", 1}, {"kind", "map"}, {"assets", all}}).toJson(QJsonDocument::Compact)); };
    CHECK(maps({map("atlantis"), map("avalon", {{"state", "trial"}}), map("camelot", {{"state", "withdrawn"}}), Depot::asset("harbor", "1.0.0")}));
    auto told = Asked("{\"do\": \"catalog\"}\n").answer();
    CHECK(told["done"] == true && told["assets"].toArray() == QJsonArray({map("atlantis"), map("avalon", {{"state", "trial"}})}) && asks("GET /depot/v1/catalog?kind=map"));
    const auto link = [](const QByteArray& name, const QByteArray& file) { return Asked("{\"do\": \"link\", \"name\": \"" + name + "\", \"version\": \"2026-12-24\", \"file\": \"" + file + "\"}\n").answer(); };
    told = link("atlantis", "atlantis-2026-12-24.pmtiles");
    CHECK(told["done"] == true && told["url"].toString().startsWith(here + "/blob/atlantis-2026-12-24.pmtiles?link=") && told["ca"].toString().toUtf8() == read(cert) && asks("GET /depot/v1/file/map/atlantis/2026-12-24/any/atlantis-2026-12-24.pmtiles"));
    const auto why = [](const QJsonObject& got, const char* one) { return got["done"] == false && got["why"] == one && !got.contains("url") && !got.contains("assets"); };
    CHECK(why(link("../plugin/atlantis", "a"), "refused") && why(link("atlantis", "../a"), "refused") && why(link("atlantis", ""), "refused"));
    CHECK(write(root + "/refuses", "404\n") && why(link("atlantis", "a"), "not_offered") && QFile::remove(root + "/refuses"));
    CHECK(depot.says("404\n") && why(Asked("{\"do\": \"catalog\"}\n").answer(), "no_depot") && exits("4") && why(Asked("{\"do\": \"catalog\"}\n").answer(), "refused") && exits({}));
    for (const char* line : {"{\"do\": \"now\"}\n", "{\"do\": \"refresh\"}\n", "{\"do\": \"install\", \"name\": \"harbor\"}\n", "{\"do\": \"remove\", \"name\": \"harbor\"}\n", "{\"do\": \"catalog\", \"kind\": \"plugin\"}\n", "{}\n"})
        CHECK(why(Asked(line).answer(), "refused"));
    CHECK(Asked("{\"do\": \"catalog\"}\n", "nobody").answer()["said"] == "not for this user" && QFile::exists(root + "/plugins/harbor/plugin.yaml"));
    std::puts("PASS MK-14 the depot's maps are told to their own user alone, with links to load them, and that user gets nothing else");
    web.quit();
    web.wait();
    return 0;
}
