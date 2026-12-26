// The installer (IVX-HMI §19.1) against a listing this test serves: every refusal
// for its own reason and with nothing changed, and a kill at any time leaves no half.
#include "../plugin/Support.h"
#include "Plugin.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDirIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <cstdio>
#include <map>

#if defined(__aarch64__)
static const QString here = "aarch64", other = "x86_64";
#else
static const QString here = "x86_64", other = "aarch64";
#endif

struct Server : QTcpServer {
    std::map<QByteArray, QByteArray> files;
    QByteArray stall, shorter, moved;  // paths treated so
    QByteArrayList asked;
    Server() {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            auto* s = nextPendingConnection();
            connect(s, &QTcpSocket::readyRead, s, [this, s] {
                if (!s->peek(65536).contains("\r\n\r\n")) return;
                const auto path = s->readAll().split(' ').value(1);
                asked.append(path);
                const auto f = files.find(path);
                if (path == moved) s->write("HTTP/1.1 302 Found\r\nLocation: /marketplace.json\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                else if (f == files.end()) s->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                else {
                    const auto& body = f->second;
                    const auto size = path == shorter ? body.size() / 2 : body.size();
                    s->write("HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number(size) + "\r\nConnection: close\r\n\r\n");
                    s->write(body.left(path == stall ? body.size() / 2 : size));
                    if (path == stall) return;
                }
                s->disconnectFromHost();
            });
        });
    }
    int packages() const { return int(std::count_if(asked.begin(), asked.end(), [](const auto& p) { return p.startsWith("/packages/"); })); }
};

struct Run {
    int code = -1;
    QString said;
};

static QString root;
static QByteArray read(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
// Every path below the installed plugins, with a hash of its bytes.
static QStringList disk() {
    QStringList out;
    QDirIterator it(root + "/var", QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const auto path = it.next();
        if (!path.endsWith("/.lock"))
            out << path + " " + QCryptographicHash::hash(read(path), QCryptographicHash::Sha256).toHex();
    }
    out.sort();
    return out;
}

struct Shop {
    Server server;
    QJsonArray plugins;
    using Files = std::map<QString, QByteArray>;

    // One version; `edit` changes what is listed after the files were hashed.
    QJsonObject version(const QString& name, const QString& number, const Files& files, const QJsonObject& edit = {}) {
        QJsonArray listed;
        for (const auto& [path, bytes] : files) {
            server.files[("/packages/" + name + "/" + number + "/" + path).toUtf8()] = bytes;
            listed.append(QJsonObject{{"path", path}, {"size", bytes.size()},
                {"sha256", QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex())}});
        }
        QJsonObject v{{"version", number}, {"targets", QJsonArray{"ivx"}}, {"files", listed}};
        if (files.count("view/" + here + "/view.so"))
            v["views"] = QJsonArray{QJsonObject{{"machine", here}, {"qt", "6.12.0"}}, QJsonObject{{"machine", other}, {"qt", "6.12.0"}}};
        for (const auto& key : edit.keys()) v[key] = edit[key];
        return v;
    }
    void list(const QString& name, const QJsonArray& versions, const QJsonObject& more = {}) {
        QJsonObject entry{{"name", name}, {"versions", versions}};
        for (const auto& key : more.keys()) entry[key] = more[key];
        for (qsizetype i = 0; i < plugins.size(); ++i)
            if (plugins[i].toObject()["name"] == name) plugins.removeAt(i--);
        plugins.append(entry);
        server.files["/marketplace.json"] = QJsonDocument(QJsonObject{{"schema", 1}, {"plugins", plugins}}).toJson();
    }
};

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    CHECK(argc == 3);  // ivx-plugin and test-radio's view
    root = qEnvironmentVariable("TEST_TMPDIR") + "/tool";
    const QString tool = argv[1];
    const auto view = read(argv[2]);
    Shop shop;
    auto& server = shop.server;
    const QByteArray allowed = "build: test\nmachine: " + here.toUtf8() + "\nqt: 6.12.0\nfacilities: [ivx-view/1]\nplugins: {install: true}\n";
    CHECK(write(root + "/platform.yaml", allowed));
    CHECK(write(root + "/services/mpd.yaml", "name: mpd\nunit: mpd.service\nsocket: unix:///run/mpd/socket\n"));
    CHECK(write(root + "/image/nina/plugin.yaml", "name: nina\nid: 12\ntargets: [ivx]\n"));
    const auto start = [&](QProcess& p, QStringList words, bool base = true) {
        words << "--platform" << root + "/platform.yaml" << "--image" << root + "/image" << "--installed" << root + "/var"
              << "--services" << root + "/services" << "--state" << root + "/state";
        if (base) words << "--base" << QString("http://127.0.0.1:%1").arg(server.serverPort());
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(tool, words);
    };
    const auto run = [&](const QStringList& words, bool base = true) {
        QProcess p;
        start(p, words, base);
        if (!QTest::qWaitFor([&] { return p.state() == QProcess::NotRunning; }, 20000)) return Run{-2, "did not end"};
        return Run{p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -3, p.readAll()};
    };
    const auto radio = [&](const QByteArray& version, const QByteArray& more = {}) {
        return Shop::Files{{"plugin.yaml", manifest("test-radio", "TestRadio.View", "version: " + version + "\n" + more)},
                           {"radio.wasm", "module " + version + QByteArray(200000, 'w')},
                           {"view/" + here + "/view.so", view}, {"view/" + other + "/view.so", "not for this machine"}};
    };
    const auto plain = [](const QByteArray& name) { return Shop::Files{{"plugin.yaml", "name: " + name + "\nversion: 1.0.0\ntargets: [ivx]\n"}}; };
    const auto home = root + "/var/test-radio";

    // PT-01: install, as the loader sees it.
    shop.list("test-radio", {shop.version("test-radio", "1.0.0", radio("1.0.0"), {{"needs", QJsonArray{"ivx-view/1"}}, {"services", QJsonArray{"mpd"}}})});
    auto r = run({"list"});
    CHECK(r.code == 0 && r.said.contains("listed     test-radio 1.0.0") && r.said.contains("image      nina"));
    r = run({"install", "test-radio"});
    if (r.code) qCritical() << r.said;
    CHECK(r.code == 0 && r.said.contains("installed  test-radio 1.0.0"));
    CHECK(ivx::readPlugin(home).outcome == ivx::PluginRead::Loaded && read(home + "/view/" + here + "/view.so") == view);
    CHECK(!QFile::exists(home + "/view/" + other) && !QFile::exists(root + "/var/.new"));
    CHECK(!server.asked.contains(("/packages/test-radio/1.0.0/view/" + other + "/view.so").toUtf8()));
    CHECK(run({"verify"}).code == 0 && run({"list"}).said.contains("installed  test-radio 1.0.0"));
    std::puts("PASS PT-01 installed, listed, right; the other machine's view not fetched");

    // PT-02: what the listing or the image already tells: refused before a file is fetched.
    const auto refuse = [&](const QStringList& words, const QString& why, int fetched, bool base = true) {
        const auto before = disk();
        server.asked.clear();
        const auto got = run(words, base);
        const bool right = got.code == 1 && got.said.contains("refused: ") && got.said.contains(why) && disk() == before &&
                           (fetched < 0 || server.packages() == fetched);
        if (!right) qCritical() << words << "wanted" << why << "got" << got.code << got.said << server.packages() << (disk() == before);
        return right;
    };
    const auto one = [&](const QString& name, const QJsonObject& edit, const QJsonObject& more = {}) {
        shop.list(name, {shop.version(name, "1.0.0", plain(name.toUtf8()), edit)}, more);
    };
    one("nina", {});
    CHECK(refuse({"install", "nina"}, "the image has a plugin of this name", 0));
    one("persona", {}, {{"carried", true}});
    CHECK(refuse({"install", "persona"}, "comes with an image", 0));
    one("phone", {{"targets", QJsonArray{"android"}}});
    CHECK(refuse({"install", "phone"}, "not for ivx", 0));
    one("needy", {{"needs", QJsonArray{"audio-focus/1"}}});
    CHECK(refuse({"install", "needy"}, "needs audio-focus/1", 0));
    one("tuner", {{"services", QJsonArray{"tunerd"}}});
    CHECK(refuse({"install", "tuner"}, "system part tunerd", 0));
    one("newer", {{"views", QJsonArray{QJsonObject{{"machine", here}, {"qt", "6.12.1"}}}}});
    CHECK(refuse({"install", "newer"}, "no view for " + here + " with Qt 6.12.0", 0));
    one("foreign", {{"views", QJsonArray{QJsonObject{{"machine", other}, {"qt", "6.12.0"}}}}});
    CHECK(refuse({"install", "foreign"}, "no view for " + here, 0));
    one("gone", {{"withdrawn", "it was loud"}});
    CHECK(refuse({"install", "gone"}, "withdrawn: it was loud", 0) && refuse({"install", "gone@1.0.0"}, "withdrawn", 0));
    CHECK(refuse({"install", "nobody"}, "not in the listing", 0) && refuse({"install", "test-radio@9.0.0"}, "9.0.0 is not in the listing", 0));
    one("egg", {{"brings", QJsonArray{"hen"}}});
    one("hen", {{"brings", QJsonArray{"egg"}}});
    CHECK(refuse({"install", "egg"}, "a circle", 0));
    one("lead", {{"brings", QJsonArray{"needy"}}});
    CHECK(refuse({"install", "lead"}, "needy 1.0.0: it needs audio-focus/1", 0));
    for (const char* path : {"../x", "a/../../x", "/etc/x", ".hidden", "a//b", "a/", ""}) {
        one("escape", {{"files", QJsonArray{QJsonObject{{"path", path}, {"size", 1}, {"sha256", QString(64, '0')}}}}});
        CHECK(refuse({"install", "escape"}, "path is not valid", 0));
    }
    one("odd", {{"removable", "no"}});
    CHECK(refuse({"install", "odd"}, "removable is not true or false", 0));
    r = run({"list"});
    CHECK(r.code == 0 && r.said.contains("not here   needy 1.0.0: it needs audio-focus/1") && r.said.contains("not here   escape"));
    // The image decides, and is asked before the network.
    CHECK(write(root + "/platform.yaml", QByteArray(allowed).replace("install: true", "install: false")));
    CHECK(refuse({"install", "test-radio"}, "does not allow it", 0) && server.asked.isEmpty() && refuse({"remove", "test-radio"}, "does not allow it", 0));
    CHECK(write(root + "/platform.yaml", allowed.left(allowed.indexOf("plugins:"))));
    CHECK(refuse({"install", "test-radio"}, "does not allow it", 0) && server.asked.isEmpty());
    CHECK(QFile::remove(root + "/platform.yaml") && refuse({"install", "test-radio"}, "cannot read platform.yaml", 0) && server.asked.isEmpty());
    CHECK(write(root + "/platform.yaml", allowed));
    CHECK(refuse({"install", "test-radio"}, "names no listing", 0, false));
    CHECK(write(root + "/platform.yaml", QByteArray(allowed).replace("install: true", "install: true, listing: {repo: a/b, commit: " + QByteArray(40, 'a') + "}")));
    CHECK(refuse({"install", "test-radio", "--commit", "main"}, "a branch is not accepted", 0, false));
    CHECK(write(root + "/platform.yaml", allowed));
    std::puts("PASS PT-02 refused by the listing or the image, before a file is fetched");

    // PT-03: what only the bytes tell. Nothing of it stays.
    const auto two = QByteArray("/packages/test-radio/2.0.0/");
    const auto update = [&](const Shop::Files& files, const QJsonObject& edit = {}) {
        shop.list("test-radio", {shop.version("test-radio", "2.0.0", files, edit), shop.version("test-radio", "1.0.0", radio("1.0.0"))});
    };
    const QStringList install{"install", "test-radio"};
    update(radio("2.0.0"));
    auto& wasm = server.files[two + "radio.wasm"];
    const auto good = wasm;
    wasm[100000] = 'x';
    CHECK(refuse(install, "radio.wasm is not the listed file", -1));
    wasm = good + "more";
    CHECK(refuse(install, "radio.wasm is larger", -1));
    wasm = good.left(good.size() - 1);
    CHECK(refuse(install, "radio.wasm is shorter", -1));
    wasm = good;
    server.shorter = two + "radio.wasm";
    CHECK(refuse(install, "radio.wasm is shorter", -1));
    server.shorter.clear();
    server.moved = two + "radio.wasm";
    CHECK(refuse(install, "HTTP 302", -1));
    server.moved.clear();
    server.files.erase(two + "radio.wasm");
    CHECK(refuse(install, "radio.wasm did not arrive", -1));
    const struct { Shop::Files files; QJsonObject edit; const char* why; } bad[] = {
        {radio("2.0.1"), {}, "says version 2.0.1"},
        {radio("2.0.0", "skill: {composition: x}\n"), {}, "rules for Nina"},
        {radio("2.0.0", "needs: [audio-focus/1]\n"), {}, "needs audio-focus/1"},
        {radio("2.0.0", "system: {services: [{name: tunerd, provided_by: image}]}\n"), {}, "system part tunerd"},
        {radio("2.0.0", "nonsense: [\n"), {}, "plugin.yaml"},
        {radio("2.0.0"), {{"views", QJsonArray{}}}, "does not name its view"},
        {{{"plugin.yaml", manifest("test-radio", "TestRadio.View", "version: 2.0.0\n")}}, {}, "no view/" },
        {{{"plugin.yaml", "name: test-radio\nversion: 2.0.0\ntargets: [host]\n"}}, {}, "not for ivx"},
        {{{"plugin.yaml", "name: somebody\nversion: 2.0.0\ntargets: [ivx]\n"}}, {}, "not the directory's"},
        {{{"plugin.yaml", "name: test-radio\nversion: 2.0.0\ntargets: [ivx]\n"}, {"installed.json", "{}"}}, {}, "own name"},
    };
    for (const auto& c : bad) {
        update(c.files, c.edit);
        CHECK(refuse(install, c.why, -1));
    }
    // What it brings for Nina: every part of it, and a prompt that she takes.
    auto told = radio("2.0.0");
    for (const char* part : {"messages.binpb", "bounds.options", "tools.yaml", "readings.yaml", "prompt.md", "rules/domain.yaml", "rules/build/sha256"})
        told["nina/" + QString(part)] = QByteArray(2048, 'n');
    const auto parts = told;
    for (const auto& [path, bytes] : parts) {
        if (!path.startsWith("nina/")) continue;
        told.erase(path);
        update(told);
        CHECK(refuse(install, (path + " is missing").toUtf8(), -1));
        told[path] = bytes;
    }
    told["nina/prompt.md"] += 'n';
    update(told);
    CHECK(refuse(install, "nina/prompt.md has 2049 bytes", -1));
    const auto lent = [&](const QByteArray& qml) {
        return Shop::Files{{"plugin.yaml", manifest("lent", qml, "version: 1.0.0\n")}, {"view/" + here + "/view.so", view}};
    };
    shop.list("lent", {shop.version("lent", "1.0.0", lent("Lent.View"))});
    CHECK(refuse({"install", "lent"}, "belongs to another plugin", -1));
    const auto its = QByteArray(view).replace("test-radio", "test-other");  // same length: the library's own name for itself
    CHECK(its != view);
    shop.list("test-other", {shop.version("test-other", "1.0.0", {{"plugin.yaml", manifest("test-other", "TestRadio.View", "version: 1.0.0\n")},
                                                                  {"view/" + here + "/view.so", its}})});
    CHECK(refuse({"install", "test-other"}, "TestRadio.View is test-radio's", -1));
    // One id is one node's address: the image's, an installed one's, one that comes with it.
    const auto numbered = [&](const char* name, int id, const QJsonObject& edit = {}) {
        shop.list(name, {shop.version(name, "1.0.0", {{"plugin.yaml", QString("name: %1\nid: %2\nversion: 1.0.0\ntargets: [ivx]\n").arg(name).arg(id).toUtf8()}}, edit)});
    };
    numbered("second", 12);
    CHECK(refuse({"install", "second"}, "its id 12 is nina's", -1));
    numbered("second", 13);
    numbered("third", 13, {{"brings", QJsonArray{"second"}}});
    CHECK(refuse({"install", "third"}, "its id 13 is second's", -1));
    CHECK(run({"install", "second"}).code == 0 && run({"install", "second"}).code == 0);  // its own is no other's
    CHECK(refuse({"install", "third"}, "its id 13 is second's", -1));
    CHECK(run({"remove", "second"}).code == 0);
    std::puts("PASS PT-03 refused by the bytes, and nothing of them left");

    // PT-07: an update comes from where the plugin came from. "localhost" is another address for the same server.
    one("extra", {});
    CHECK(run({"install", "extra"}).code == 0);
    const auto elsewhere = QString("http://localhost:%1").arg(server.serverPort()), here_ = QString("http://127.0.0.1:%1").arg(server.serverPort());
    CHECK(refuse({"install", "extra", "--base", elsewhere}, "extra came from " + here_ + ", not from " + elsewhere, 0, false));
    CHECK(run({"install", "extra", "--base", here_ + "/"}, false).code == 0);
    const auto record = root + "/var/extra/installed.json";
    // A listing at one commit, and at the next.
    for (const auto digit : {'a', 'b'}) {
        const auto at = "/" + QByteArray(40, digit);
        for (const QByteArray path : {"/marketplace.json", "/packages/extra/1.0.0/plugin.yaml"}) server.files[at + path] = server.files[path];
    }
    const auto at = [&](char digit) { return here_ + "/" + QString(40, digit); };
    CHECK(run({"install", "extra", "--base", at('a')}, false).code == 0 && run({"install", "extra", "--base", at('b')}, false).code == 0);
    CHECK(read(record).contains(at('b').toUtf8()));
    CHECK(write(record, QByteArray(read(record)).replace("\"from\"", "\"form\"")));
    CHECK(refuse({"install", "extra"}, "where from is not known", 0));
    CHECK(run({"remove", "extra"}).code == 0 && run({"install", "extra", "--base", elsewhere}, false).code == 0 && run({"remove", "extra"}).code == 0);
    // Listed by its sources alone.
    one("hvac", {{"files", QJsonArray{}}, {"source", QJsonObject{{"repository", "a/b"}, {"commit", QString(40, 'a')}}}});
    CHECK(refuse({"install", "hvac"}, "comes with the image", 0) && run({"list"}).said.contains("not here   hvac 1.0.0: it comes with the image"));
    one("both", {{"source", QJsonObject{{"repository", "a/b"}, {"commit", QString(40, 'a')}}}});
    CHECK(run({"install", "both"}).code == 0 && run({"remove", "both"}).code == 0);
    std::puts("PASS PT-07 an update from its own listing only; what is listed by its sources comes with the image");

    // PT-08: an image's plugins where it is built, for this machine or the other.
    for (const auto& machine : {here, other}) {
        const auto tree = root + "/tree-" + machine, plugins = tree + "/usr/share/ivx/plugins";
        const auto put = [&](const QString& path, const QByteArray& bytes) { return write(plugins + "/" + path, bytes); };
        const auto looked = [&](int code, const QString& says) {
            const auto got = run({"check", tree}, false);
            const bool right = got.code == code && got.said.contains(says);
            if (!right) qCritical() << "wanted" << code << says << "got" << got.code << got.said;
            return right;
        };
        CHECK(looked(1, "cannot read platform.yaml"));
        CHECK(write(tree + "/etc/ivx/platform.yaml", "build: test\nmachine: " + machine.toUtf8() + "\nqt: 6.12.0\nfacilities: [ivx-view/1]\n"));
        CHECK(looked(1, "has no plugin"));
        CHECK(write(tree + "/etc/ivx/services.d/mpd.yaml", "name: mpd\nunit: mpd.service\nsocket: unix:///run/mpd/socket\n"));
        CHECK(put("test-radio/plugin.yaml", manifest("test-radio", "TestRadio.View", "version: 1.0.0\n")));
        CHECK(put("test-radio/view/" + machine + "/view.so", view));
        CHECK(put("nina/plugin.yaml", "name: nina\nid: 12\ntargets: [ivx]\n"));
        CHECK(put("asks/plugin.yaml", "name: asks\nid: 13\ntargets: [ivx]\nneeds: [web-view/1]\n"));
        CHECK(looked(0, "not here   asks needs web-view/1"));  // no fault: an image without the web engine
        CHECK(put("second/plugin.yaml", "name: second\nid: 12\ntargets: [ivx]\n"));
        CHECK(looked(1, "wrong: second: its id 12 is nina's"));
        CHECK(put("second/plugin.yaml", "name: second\nid: 14\ntargets: [ivx]\n"));
        CHECK(looked(0, "read       second"));
        CHECK(put("second/nina/prompt.md", QByteArray(2049, 'n')));
        CHECK(looked(1, "wrong: second: nina/messages.binpb is missing"));
        for (const char* part : {"messages.binpb", "bounds.options", "tools.yaml"}) CHECK(put("second/nina/" + QString(part), "x"));
        CHECK(looked(1, "second: nina/prompt.md has 2049 bytes"));
        CHECK(put("second/nina/prompt.md", "x"));
        CHECK(put("twin/plugin.yaml", manifest("twin", "TestRadio.View", "version: 1.0.0\n")));
        CHECK(looked(1, "twin: view.library: no view/" + machine + "/view.so"));
        CHECK(put("twin/view/" + machine + "/view.so", view));
        CHECK(looked(1, "twin: its view.qml TestRadio.View is test-radio's"));
        CHECK(put("twin/plugin.yaml", manifest("twin", "Twin.View", "version: 1.0.0\n")));
        CHECK(put("persona-elio/plugin.yaml", "name: persona-elio\nid: 7\nkind: persona\nversion: 1.0.0\ntargets: [ivx]\nprovides: {persona: elio}\n"));
        CHECK(looked(1, "persona-elio: persona.yaml is missing"));
        CHECK(write(tree + "/etc/ivx/services.d/odd.yaml", "name: even\n") && looked(1, "wrong: odd.yaml: "));
    }
    CHECK(run({"check"}, false).code == 2);
    std::puts("PASS PT-08 an image's plugins, checked where it is built");

    // PT-06: a persona: files that Nina reads, these and no others.
    Shop::Files elio{{"plugin.yaml", "name: persona-elio\nid: 7\nkind: persona\nversion: 1.0.0\ntargets: [ivx]\nprovides: {persona: elio}\n"}};
    for (const char* file : {"persona.yaml", "persona.md", "temperament.yaml", "ontology.yaml", "CREDIT.md", "face/neutral.webp", "face/blink.webp",
                             "face-work/neutral.webp"}) elio[file] = "x";
    const auto stands = [&](const Shop::Files& files) { shop.list("persona-elio", {shop.version("persona-elio", "1.0.0", files, {})}); };
    const QStringList his{"install", "persona-elio"};
    const auto without = [&](std::initializer_list<const char*> gone) {
        auto files = elio;
        for (const char* file : gone) files.erase(file);
        stands(files);
    };
    const auto with = [&](const char* file, const QByteArray& bytes = "x") {
        auto files = elio;
        files[file] = bytes;
        stands(files);
    };
    without({"CREDIT.md"});
    CHECK(refuse(his, "CREDIT.md is missing", -1));
    without({"face/neutral.webp"});
    CHECK(refuse(his, "face/neutral.webp is missing", -1));
    without({"face/neutral.webp", "face/blink.webp", "face-work/neutral.webp"});
    CHECK(refuse(his, "no face", -1));
    for (const char* file : {"wake/model.onnx", "run.sh", "nina/tools.yaml", "view/x86_64/view.so", "face/other.webp", "face/deep/neutral.webp"}) {
        with(file);
        CHECK(refuse(his, QString(file) + " is nothing that a persona has", -1));
    }
    with("persona.md", QByteArray(8 << 20, 'x'));
    CHECK(refuse(his, "at most 8 MiB", -1));
    with("plugin.yaml", elio["plugin.yaml"] + "view: {title: x}\n");
    CHECK(refuse(his, "no view", -1));
    stands(elio);
    CHECK(run(his).code == 0 && QFile::exists(root + "/var/persona-elio/face/blink.webp") && run({"verify"}).code == 0);
    CHECK(run({"remove", "persona-elio"}).code == 0 && !QFile::exists(root + "/var/persona-elio"));
    std::puts("PASS PT-06 a persona: its files and no others");

    // PT-04: killed while a file arrives, at a first install and at an update; two at once.
    update(radio("2.0.0"));
    one("first", {});
    const auto killed = [&](const QStringList& words, const QByteArray& path) {
        const auto before = disk();
        server.stall = path;
        server.asked.clear();
        QProcess p;
        start(p, words);
        const bool there = QTest::qWaitFor([&] { return server.asked.contains(path) && QDir(root + "/var/.new").exists(); }, 10000);
        const auto second = run({"install", "first"});
        const bool alone = second.code == 1 && second.said.contains("another ivx-plugin is at work");
        p.kill();
        p.waitForFinished();
        server.stall.clear();
        auto now = disk();
        const bool part = now != before;  // what was fetched so far, out of the loader's sight
        now.removeIf([](const QString& s) { return s.contains("/var/.new"); });
        for (const auto& dir : ivx::pluginDirs({root + "/var"})) if (dir.name.startsWith('.')) return false;
        return there && alone && part && now == before;
    };
    CHECK(killed(install, two + "radio.wasm") && ivx::readPlugin(home).manifest.version == "1.0.0" && run({"verify"}).code == 0);
    const auto kept = root + "/state/test-radio", others = root + "/state/other/settings";
    CHECK(write(kept + "/settings", "step=5\n") && write(kept + "/deep/er", "x") && write(others, "x"));
    CHECK(run(install).code == 0 && QFile::exists(kept + "/settings"));
    CHECK(run({"remove", "test-radio"}).code == 0 && !QFile::exists(home) && !QFile::exists(root + "/var/.new"));
    CHECK(!QFile::exists(kept) && QFile::exists(others));  // what it kept goes with it, and nobody else's
    CHECK(killed(install, two + "radio.wasm") && !QFile::exists(home));
    CHECK(run({"install", "test-radio@1.0.0"}).code == 0 && !QFile::exists(root + "/var/.new"));
    std::puts("PASS PT-04 killed: the old one or none, never a half; one installer at a time");

    // PT-05: an update, what it brings, removing, and a changed disk.
    auto reads = parts;  // one that only reads: no rules, none of the three
    for (const char* part : {"readings.yaml", "rules/domain.yaml", "rules/build/sha256"}) reads.erase("nina/" + QString(part));
    update(reads);
    CHECK(run(install).code == 0 && QFile::exists(home + "/nina/tools.yaml") && !QFile::exists(home + "/nina/rules"));
    one("extra", {});
    update(parts, {{"brings", QJsonArray{"extra", "nina"}}});  // nina: the image's, nothing to do
    r = run(install);
    CHECK(read(home + "/nina/prompt.md").size() == 2048 && QFile::exists(home + "/nina/rules/build/sha256"));
    CHECK(r.code == 0 && r.said.indexOf("extra 1.0.0") >= 0 && r.said.indexOf("extra 1.0.0") < r.said.indexOf("test-radio 2.0.0"));
    CHECK(ivx::readPlugin(home).manifest.version == "2.0.0" && !QFile::exists(root + "/var/.new") && run({"verify"}).code == 0);
    CHECK(refuse({"remove", "extra"}, "test-radio needs it", -1) && refuse({"remove", "nina"}, "the image's", -1) &&
          refuse({"remove", "nobody"}, "not installed", -1) && refuse({"remove", ".."}, "not installed", -1));
    const auto broken = [&](const QString& why) {
        const auto got = run({"verify"});
        return got.code == 1 && got.said.contains("wrong      test-radio " + why) && got.said.contains("right      extra");
    };
    CHECK(write(home + "/radio.wasm", "x") && broken("radio.wasm was changed"));
    CHECK(QFile::remove(home + "/radio.wasm") && broken("radio.wasm is missing"));
    CHECK(write(root + "/outside", good) && QFile::link(root + "/outside", home + "/radio.wasm") && broken("radio.wasm is a link"));
    CHECK(QFile::remove(home + "/radio.wasm") && write(home + "/radio.wasm", good) && write(home + "/.more", "x") && broken(".more was added"));
    CHECK(QFile::remove(home + "/" + "installed.json") && broken("test-radio has no record"));
    CHECK(run({"remove", "test-radio"}).code == 0 && run({"remove", "extra"}).code == 0 && disk().isEmpty());

    // PT-FLAGS: what belongs to the car is updated and not removed, by its own word.
    const auto keeper = [&](const QByteArray& number, const QByteArray& flags, const QJsonObject& listed) {
        shop.list("keeper", {shop.version("keeper", number, {{"plugin.yaml", "name: keeper\nversion: " + number + "\ntargets: [ivx]\n" + flags}}, listed)});
    };
    const QJsonObject both{{"preinstalled", true}, {"removable", false}};
    keeper("1.0.0", "preinstalled: true\nremovable: false\n", {});
    CHECK(refuse({"install", "keeper"}, "the listing says otherwise", 1));
    keeper("1.0.0", "", both);
    CHECK(refuse({"install", "keeper"}, "the listing says otherwise", 1));
    keeper("1.0.0", "removable: false\n", {{"removable", false}});
    CHECK(refuse({"install", "keeper"}, "removable: false is of a plugin that is preinstalled", 1));
    keeper("1.0.0", "preinstalled: maybe\n", both);
    CHECK(refuse({"install", "keeper"}, "preinstalled must be true or false", 1));
    keeper("1.0.0", "preinstalled: true\nremovable: false\n", both);
    CHECK(run({"install", "keeper"}).code == 0 && refuse({"remove", "keeper"}, "belongs to the car", -1));
    keeper("1.1.0", "preinstalled: true\nremovable: false\n", both);
    CHECK(run({"install", "keeper"}).code == 0 && run({"list"}).said.contains("installed  keeper 1.1.0") && refuse({"remove", "keeper"}, "belongs to the car", -1));
    keeper("1.2.0", "preinstalled: true\n", {{"preinstalled", true}});
    CHECK(run({"install", "keeper"}).code == 0 && run({"remove", "keeper"}).code == 0 && disk().isEmpty());
    std::puts("PASS PT-FLAGS what belongs to the car is updated and not removed; the listing and the plugin say the same of it");
    CHECK(run({}).code == 2 && run({"install"}).code == 2 && run({"install", "a", "b"}).code == 2);
    std::puts("PASS PT-05 an update, what it brings, removing, and a changed file found");
}
