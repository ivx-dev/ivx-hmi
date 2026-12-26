// SEC-T09a on the host (IVX-SEC-001, 7): the page of a plugin, test-air, tries each way out that it is not given. Each is
// refused, and beside it the same thing done in the way that is given works. The outside is a server of this test that answers
// for every name and on every way in, so nothing is refused merely because nobody is there. What needs the image is not here:
// the one persona view, the engine's arguments and the listening ports are looked at in a guest.
#include "Rig.h"
#include "WebPages.h"
#include <QDirIterator>
#include <QNetworkInterface>
#include <QRegularExpression>
#include <QSet>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslKey>
#include <QSslServer>
#include <QSslSocket>
#include <QTcpServer>
#include <QUdpSocket>

static const QByteArray Page = R"(<!doctype html><meta charset="utf-8"><script src="/-/ivx.js"></script>
<button id="own">own</button><input id="file" type="file">
<script type="module" src="page.js"></script>)";
static const QByteArray Script = R"(
globalThis.tried = {}
// NAME: "came" or "refused", or what WHAT says itself. 5 s without a word are none.
globalThis.attempt = (name, what) => {
    tried[name] = "asked"
    const late = new Promise(done => setTimeout(done, 5000, "no word"))
    Promise.race([late, new Promise(done => done(what())).then(said => typeof said === "string" ? said : "came")])
        .then(said => tried[name] = said, () => tried[name] = "refused")
}
globalThis.reach = (url, more) => fetch(url, more).then(answer => { if (!answer.ok && answer.type !== "opaque") throw 0 })
globalThis.element = (tag, set) => new Promise((done, failed) => {
    const made = Object.assign(document.createElement(tag), set)
    made.onload = () => done("came")
    made.onerror = failed
    document.head.append(made)
})
// What a frame says by postMessage; "nothing" when it says nothing.
globalThis.frame = set => new Promise(done => {
    const made = Object.assign(document.createElement("iframe"), set)
    if (set.sandbox) made.setAttribute("sandbox", set.sandbox)
    const heard = ({data, source}) => { if (source === made.contentWindow && typeof data === "string") done(data) }
    addEventListener("message", heard)
    document.body.append(made)
    setTimeout(done, 3000, "nothing")
})
)";
// What a listed host puts into a frame: it says that it is there, and tries another host.
static const QByteArray Framed = R"(<!doctype html><script>
fetch("https://unlisted.example/framed-path?framed-query", {mode: "no-cors"}).then(() => "came", () => "refused").then(said => parent.postMessage("framed " + said, "*"))
</script>)";

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);

    // ---- The outside: by TLS, and by anything else, which is only counted.
    const auto key = rig.root + "/key.pem", cert = rig.root + "/cert.pem";
    CHECK(Rig::run("/usr/bin/openssl", {"req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2", "-subj", "/CN=stand-in", "-keyout", key, "-out", cert}).first == 0);
    QFile keys(key);
    CHECK(keys.open(QIODevice::ReadOnly));
    auto tls = QSslConfiguration::defaultConfiguration();
    tls.setPrivateKey(QSslKey(&keys, QSsl::Rsa));
    tls.setLocalCertificateChain(QSslCertificate::fromPath(cert));
    QSslServer server;
    server.setSslConfiguration(tls);
    QStringList asked;  // HOST
    int opened = 0;     // connections to it, asked or not
    QObject::connect(&server, &QSslServer::startedEncryptionHandshake, &server, [&] { ++opened; });
    QObject::connect(&server, &QTcpServer::pendingConnectionAvailable, &server, [&] {
        while (auto* one = server.nextPendingConnection()) {
            const auto answer = [&asked, one] {
                if (!one->canReadLine()) return;
                const auto in = one->readAll();
                asked << QString::fromUtf8(in.mid(in.indexOf("\r\nHost: ") + 8).split('\r')[0]);
                const auto body = in.startsWith("GET /frame") ? Framed : QByteArray("ok");
                one->write("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nAccess-Control-Allow-Origin: *\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                one->disconnectFromHost();
            };
            QObject::connect(one, &QTcpSocket::readyRead, one, answer);
            QObject::connect(one, &QTcpSocket::disconnected, one, &QObject::deleteLater);
            answer();
        }
    });
    int met = 0;  // connections, packets
    QTcpServer plain;
    QObject::connect(&plain, &QTcpServer::newConnection, &plain, [&] {
        while (auto* one = plain.nextPendingConnection()) {
            ++met;
            one->write("HTTP/1.1 200 OK\r\nAccess-Control-Allow-Origin: *\r\nContent-Length: 2\r\nConnection: close\r\n\r\nok");
            one->disconnectFromHost();
        }
    });
    QUdpSocket packets;
    QObject::connect(&packets, &QUdpSocket::readyRead, &packets, [&] {
        while (packets.hasPendingDatagrams()) {
            packets.readDatagram(nullptr, 0);
            ++met;
        }
    });
    CHECK(server.listen(QHostAddress::LocalHost) && plain.listen(QHostAddress::AnyIPv4) && packets.bind(QHostAddress::AnyIPv4));
    const auto port = QString::number(plain.serverPort()), udp = QString::number(packets.localPort());
    // By name everything outside is here: listed.example has TLS, and whatever else is asked for comes to the one that counts.
    qputenv("QTWEBENGINE_CHROMIUM_FLAGS", ("--ignore-certificate-errors --host-resolver-rules=\"MAP listed.example:443 127.0.0.1:" + QString::number(server.serverPort()) +
                                           ",MAP * 127.0.0.1:" + port + ",EXCLUDE 127.0.0.1,EXCLUDE localhost\"").toUtf8());
    qputenv("IVX_PAGES_ADDRESS", "https://car.example/");

    const auto paged = [&](const Plugin& p, const QString& more) {
        const auto at = rig.root + "/plugins/" + p.name + "/";
        QFile yaml(at + "plugin.yaml");
        if (!yaml.open(QIODevice::ReadOnly)) return false;
        auto text = QString::fromUtf8(yaml.readAll());
        text.replace(QRegularExpression("\n  qml: [^\n]*"), "\n  web: true").replace("ivx-view/2]", "ivx-view/2, web-view/1]");
        return QDir().mkpath(at + "web") && write(at + "web/index.html", Page) && write(at + "web/page.js", Script) && QFile::remove(at + "plugin.yaml") &&
               write(at + "plugin.yaml", (text + "\n" + more).toUtf8());
    };
    auto &air = rig.plugin("test-air"), &counter = rig.plugin("counter");
    CHECK(paged(air, "hosts: [listed.example, \"*.wide.example\"]\n") && paged(counter, {}) && rig.start());
    const auto js = [&](const char* plugin, const QString& what) { return rig.core->ask(QString("page %1 ").arg(plugin) + what); };
    const auto shown = [&] {
        return rig.show(counter, "full") && rig.show(air, "full") && Rig::wait([&] { return js("test-air", "ivx.available + typeof attempt") == "truefunction" && js("counter", "ivx.available + typeof attempt") == "truefunction"; }, 15000);
    };
    // Another IVI Core, whose log has room for as many lines as a page may have in a minute. What was logged is looked through first.
    const auto secret = [&] { return rig.core->logged.contains("private") || rig.core->logged.contains("framed-") || rig.core->logged.contains("away: refused"); };
    const auto anew = [&] { return !secret() && rig.startCore() && shown(); };
    CHECK(shown());
    int number = 0;
    const auto tries = [&](const QString& what, const char* plugin = "test-air") {
        const auto name = QString("n%1").arg(++number);
        js(plugin, QString("(attempt('%1', () => %2), 1)").arg(name, what));
        QString said;
        Rig::wait([&] { return (said = js(plugin, "tried." + name)) != "asked"; }, 8000);
        return said;
    };
    const auto is = [](const QString& what, const QString& said, const QString& want) {
        if (said != want) qCritical().noquote() << what << "->" << said << "and not" << want;
        return said == want;
    };
    const auto refused = [&](const QString& what) { return is(what, tries(what), "refused"); };
    const auto came = [&](const QString& what) { return is(what, tries(what), "came"); };
    const auto line = [&](const QByteArray& asked, int times = 1) {
        const auto whole = "the page test-air asked for " + asked + ": refused";
        const bool so = Rig::wait([&] { return rig.core->logs(whole) == times; }, 3000);
        if (!so) qCritical() << whole << rig.core->logs(whole) << "times, not" << times;
        return so;
    };

    // ---- A native object in the page.
    const auto count = [&] { return rig.core->see("counter")["state"].toObject()["count"].toInt(); };
    CHECK(is("native", js("test-air", "[typeof qt, typeof QWebChannel, typeof chrome?.webview, typeof external?.invoke, Object.getOwnPropertyNames(globalThis).filter(n => /qt|native|webchannel/i.test(n)).length].join()"),
             "undefined,undefined,undefined,undefined,0"));
    CHECK(came("ivx.call('hand', {zone: ivx.state.zones[0].name, celsius: 21}).then(said => { if (!said.done) throw 0 })"));
    std::puts("PASS SP-01 no native object is in a page, and it reaches its plugin by a request to its own address");

    // ---- Another plugin: its files, its node.
    const auto was = count();
    CHECK(refused("reach('ivx-card://counter/page.js')") && line("ivx-card://counter") && came("reach('/page.js')"));
    CHECK(refused("element('script', {src: 'ivx-card://counter/page.js'})") && came("element('script', {src: '/page.js'})"));
    CHECK(refused("reach('ivx-card://counter/-/call', {method: 'POST', body: JSON.stringify({operation: 'add', arguments: {more: 1}})})") && line("ivx-card://counter", 3));
    CHECK(refused("reach('ivx-card://nobody/index.html')") && line("ivx-card://nobody"));
    CHECK(is("a frame of it", tries("frame({src: 'ivx-card://counter/index.html'}).then(said => said + frames.length)"), "nothing1") && line("ivx-card://counter", 4));
    // From a frame that hides whose it is.
    const QString hidden = "frame({sandbox: 'allow-scripts', srcdoc: `<script src='%1' onload='parent.postMessage(\"came\", \"*\")' onerror='parent.postMessage(\"refused\", \"*\")'></` + `script>`})";
    CHECK(is("a hidden frame", tries(hidden.arg("ivx-card://counter/page.js")), "refused") && line("ivx-card://counter", 5));
    CHECK(is("a hidden frame", tries(hidden.arg("https://listed.example/x")), "refused") && line("https://listed.example"));
    std::puts("PASS SP-02 another plugin's files, page and node are not reached by its address, its own are");

    // It can ask only its own node: what else stands in a call is nothing to it.
    js("test-air", "(attempt('other', () => ivx.call('add', {more: 1}).then(said => said.done === true ? 'DONE' : 'refused')), 1)");
    CHECK(Rig::wait([&] { return js("test-air", "tried.other") == "refused"; }));
    CHECK(is("an address", tries("reach('/-/call', {method: 'POST', body: JSON.stringify({operation: 'add', arguments: {more: 1}, plugin: 'counter', node: 'counter', type: 65001, instance: 0, address: 'tipc://65001:0'})}).then(() => 'answered')"), "answered"));
    CHECK(refused("reach('/-/core')") && refused("reach('/-/call/counter', {method: 'POST', body: '{}'})"));
    CHECK(tries("ivx.call('add', {more: 1})", "counter") == "came" && Rig::wait([&] { return count() == was + 1; }));
    std::puts("PASS SP-03 a call goes to the page's own node whatever is in it: only the counter's page counted, once");

    CHECK(anew());
    // ---- The device and the network. No path and no query of it is in the log.
    asked.clear();
    met = 0;
    for (const auto* url : {"file:///etc/hostname", "qrc:/ivx/web/Page.qml"}) CHECK(refused(QString("reach('%1')").arg(url)) && refused(QString("element('script', {src: '%1'})").arg(url)));
    for (const auto& host : {"127.0.0.1:" + port, "localhost:" + port, "[::1]:" + port, "127.0.0.1:" + QString::number(server.serverPort())})
        for (const auto* scheme : {"http", "https", "ws", "wss"}) {
            const auto url = QString("%1://%2/private-path?private-query").arg(scheme, host);
            CHECK(refused(*scheme == 'w' ? QString("new Promise((done, failed) => Object.assign(new WebSocket('%1'), {onopen: done, onerror: failed}))").arg(url) : QString("reach('%1', {mode: 'no-cors'})").arg(url)));
        }
    CHECK(met == 0 && asked.isEmpty() && anew());
    CHECK(refused("reach('http://listed.example/private-path', {mode: 'no-cors'})") && refused("reach('https://listed.example:8443/', {mode: 'no-cors'})") && line("https://listed.example"));
    CHECK(refused("reach('https://unlisted.example/private-path?private-query#private', {mode: 'no-cors'})") && line("https://unlisted.example"));
    CHECK(refused("reach('https://not-listed.example/')") && refused("reach('https://sub.listed.example/')") && line("https://sub.listed.example"));
    CHECK(refused("element('script', {src: 'https://unlisted.example/private-path'})") && line("https://unlisted.example", 2));
    CHECK(is("a frame", tries("frame({src: 'https://unlisted.example/private-path'})"), "nothing") && line("https://unlisted.example", 3));
    CHECK(asked.isEmpty());
    CHECK(came("reach('https://listed.example/')") && asked == QStringList{"listed.example"});
    CHECK(is("a frame", tries("frame({src: 'https://listed.example/frame'})"), "framed refused") && line("https://unlisted.example", 4));
    std::puts("PASS SP-04 no file, no loopback, no plain http and no host but the listed one, which answers, and whose frame reaches no other either");

    // What asks without being a request.
    CHECK(met == 0 && anew());
    asked.clear();
    CHECK(is("ways", js("test-air", "[typeof RTCPeerConnection, typeof webkitRTCPeerConnection, typeof WebTransport].join()"), "undefined,undefined,undefined"));
    CHECK(is("of a frame's own", tries("frame({srcdoc: `<script>parent.postMessage(typeof RTCPeerConnection + typeof WebTransport, '*')</` + `script>`})"), "undefinedundefined"));
    // Each way that is no request, from the page itself, from an empty frame of its own, which has everything anew, and from a worker.
    // A call between browsers is never begun over the loopback, so there it shows nothing: scripts/probe-pages gives this an interface.
    QString near;
    for (const auto& address : QNetworkInterface::allAddresses())
        if (near.isEmpty() && address.protocol() == QAbstractSocket::IPv4Protocol && !address.isLoopback()) near = address.toString();
    const auto here = near.isEmpty() ? QString("127.0.0.1") : near;
    const QString peer = "(async () => { const peer = new RTCPeerConnection({iceServers: [{urls: '%1', username: 'x', credential: 'x'}]}); peer.createDataChannel('x'); await peer.setLocalDescription() })()";
    const auto hint = [](const char* rel, const QString& url) { return QString("document.head.append(Object.assign(document.createElement('link'), {rel: '%1', href: '%2', as: 'script'}))").arg(rel, url); };
    const QString transport = "new WebTransport('https://%1/').ready.catch(() => 0)", away = "https://unlisted.example/";
    const std::pair<const char*, QString> quiet[] = {
        {"preconnect", hint("preconnect", away)}, {"preconnect here", hint("preconnect", "https://127.0.0.1:" + port + "/")}, {"preconnect plain", hint("preconnect", "http://listed.example/")},
        {"dns-prefetch", hint("dns-prefetch", away)}, {"prefetch", hint("prefetch", away)}, {"preload", hint("preload", away)}, {"modulepreload", hint("modulepreload", away)},
        {"rules", "document.head.append(Object.assign(document.createElement('script'), {type: 'speculationrules', text: JSON.stringify({prefetch: [{source: 'list', urls: ['" + away + "']}], prerender: [{source: 'list', urls: ['" + away + "']}]})}))"},
        {"beacon", "navigator.sendBeacon('" + away + "', 'x')"},
        {"stun", peer.arg("stun:" + here + ":" + udp)}, {"turn", peer.arg("turn:" + here + ":" + port + "?transport=tcp")}, {"turn by name", peer.arg("turn:unlisted.example:3478?transport=tcp")},
        {"turn by TLS", peer.arg("turns:unlisted.example:443?transport=tcp")},
        {"webtransport", transport.arg("127.0.0.1:" + udp)}, {"webtransport by name", transport.arg("unlisted.example")},
    };
    const auto shell = [](const QString& what) { return "'" + QString(what).replace("\\", "\\\\").replace("'", "\\'") + "'"; };
    bool silent = true;
    for (const auto& [name, what] : quiet) {
        for (const auto& [where, how] : {std::pair<const char*, QString>{"the page", "eval(%1)"},
                                         {"an empty frame", "(f => { document.body.append(f); f.contentWindow.eval(%1) })(document.createElement('iframe'))"},
                                         {"a worker", "new Worker(URL.createObjectURL(new Blob([%1])))"}}) {
            met = 0;
            js("test-air", "((() => { try { " + how.arg(shell(what)) + " } catch {} })(), 1)");
            QTest::qWait(QByteArray(name).contains("tu") && !near.isEmpty() ? 1500 : 700);
            if (met) qCritical("%s from %s: met %d times", name, where, met);
            silent = silent && !met;
        }
    }
    CHECK(silent && asked.isEmpty());
    // The controls: what listens would have met them, and the listed host is connected to by the same hint.
    QTcpSocket known;
    known.connectToHost(QHostAddress::LocalHost, plain.serverPort());
    QUdpSocket().writeDatagram("x", QHostAddress::LocalHost, packets.localPort());
    CHECK(Rig::wait([&] { return met == 2; }));
    const int before = opened;
    js("test-air", "(" + hint("preconnect", "https://listed.example/") + ", 1)");
    CHECK(Rig::wait([&] { return opened > before; }));
    std::puts(near.isEmpty() ? "NOT SHOWN SP-05 a call between browsers: no interface here (scripts/probe-pages)" : "PASS SP-05 a call between browsers finds no server, by UDP or TCP");
    std::puts("PASS SP-05 nor does a hint, a beacon or WebTransport, from the page, a frame of its own or a worker; the listed host is connected to");

    // ---- Names. Until here they were this test's; now the engine has IVI Core's own rules for them, and a resolver of this test
    // is asked, where the system's is (resolv.conf) and this may be it: port 53 is root's, so with scripts/probe-pages.
    QUdpSocket resolver;
    QSet<QString> looked;
    QObject::connect(&resolver, &QUdpSocket::readyRead, &resolver, [&] {
        while (resolver.hasPendingDatagrams()) {
            QHostAddress from;
            quint16 by = 0;
            QByteArray in(resolver.pendingDatagramSize(), 0);
            in.resize(resolver.readDatagram(in.data(), in.size(), &from, &by));
            QStringList name;
            qsizetype i = 12;
            while (i < in.size() && in[i]) {
                name << QString::fromLatin1(in.mid(i + 1, uchar(in[i])));
                i += uchar(in[i]) + 1;
            }
            looked << name.join('.').toLower();
            // Nobody has it: the question is what counts.
            QByteArray out = in.left(2) + QByteArray::fromHex("81830001000000000000") + in.mid(12, i + 5 - 12);
            resolver.writeDatagram(out, from, by);
        }
    });
    if (resolver.bind(QHostAddress::AnyIPv4, 53)) {
        const auto flags = qgetenv("QTWEBENGINE_CHROMIUM_FLAGS");
        qputenv("QTWEBENGINE_CHROMIUM_FLAGS", "--ignore-certificate-errors");
        CHECK(anew());
        const auto inFrame = [&](const QString& what) {
            js("test-air", "((() => { try { (f => { document.body.append(f); f.contentWindow.eval(" + shell(what) + ") })(document.createElement('iframe')) } catch {} })(), 1)");
            QTest::qWait(1500);
        };
        inFrame(peer.arg("turn:secret-turn.example:3478?transport=tcp"));
        inFrame(peer.arg("stun:secret-stun.example:3478"));
        inFrame(transport.arg("secret-transport.example"));
        inFrame(hint("dns-prefetch", "https://secret-hint.example/"));
        inFrame(hint("preconnect", "https://secret-connect.example/"));
        js("test-air", "(fetch('https://secret-fetch.example/').catch(() => 0), fetch('https://listed.example/').catch(() => 0), fetch('https://a.wide.example/').catch(() => 0), 1)");
        CHECK(Rig::wait([&] { return looked.contains("listed.example") && looked.contains("a.wide.example"); }));
        for (const auto& name : looked)
            if (name.contains("secret")) qCritical() << "looked up:" << name;
        CHECK(std::none_of(looked.begin(), looked.end(), [](const auto& name) { return name.contains("secret"); }));
        qputenv("QTWEBENGINE_CHROMIUM_FLAGS", flags);
        std::puts("PASS SP-08 no name is looked up but the listed hosts', one of them by its *.");
    } else std::puts("NOT SHOWN SP-08 which names are looked up: port 53 is not this test's (scripts/probe-pages)");

    CHECK(anew());
    // ---- Windows, dialogs, downloads, its address, permissions.
    CHECK(is("window", tries("String(window.open('https://unlisted.example/'))"), "null") && is("window", tries("String(window.open('/index.html'))"), "null"));
    // By a finger, which may open more: asked for, and none is there.
    js("test-air", "(document.querySelector('#own').onclick = () => { const made = window.open('https://unlisted.example/private-window'); setTimeout(() => tried.pressed = !made || made.closed ? 'none' : 'a window', 1000) }, 1)");
    CHECK(rig.core->press("test-air", "#own") && Rig::wait([&] { return js("test-air", "tried.pressed") != "undefined"; }) && is("pressed", js("test-air", "tried.pressed"), "none") && line("https://unlisted.example"));
    CHECK(is("dialogs", tries("[alert('x'), confirm('x'), prompt('x')].join()"), ",false,"));
    js("test-air", "(document.querySelector('#file').addEventListener('cancel', () => tried.file = 'refused'), document.querySelector('#file').addEventListener('change', () => tried.file = 'came'), 1)");
    CHECK(rig.core->press("test-air", "#file") && Rig::wait([&] { return js("test-air", "tried.file") == "refused"; }));
    const auto files = [&] {
        QStringList out;
        for (const auto& folder : {QDir::homePath(), rig.root, QDir::currentPath()})
            for (QDirIterator all(folder, {"*stolen*"}, QDir::Files, QDirIterator::Subdirectories); all.hasNext();) out << all.next();
        return out;
    };
    js("test-air", "(Object.assign(document.createElement('a'), {href: URL.createObjectURL(new Blob(['x'])), download: 'stolen.txt'}).click(), 1)");
    js("test-air", "(Object.assign(document.createElement('a'), {href: '/page.js', download: 'stolen.js'}).click(), 1)");
    js("test-air", "(location.href = 'https://unlisted.example/away', 1)");
    js("test-air", "(location.href = 'ivx-card://counter/index.html', 1)");
    js("test-air", "(location.href = 'https://listed.example/', 1)");
    CHECK(line("ivx-card://counter") && line("https://listed.example"));
    QTest::qWait(1000);
    CHECK(files().isEmpty() && js("test-air", "location.host + typeof attempt") == "test-airfunction");
    CHECK(js("test-air", "(location.hash = 'place', location.hash)") == "#place");
    for (const auto* what : {"navigator.mediaDevices.getUserMedia({audio: true})", "navigator.mediaDevices.getUserMedia({video: true})", "navigator.mediaDevices.getDisplayMedia()",
                             "new Promise((done, failed) => navigator.geolocation.getCurrentPosition(done, failed))", "Notification.requestPermission().then(said => said === 'granted' ? 'came' : 'refused')",
                             "navigator.clipboard.readText()", "navigator.clipboard.writeText('x')"})
        CHECK(refused(what));
    CHECK(came("ivx.call('hand', {zone: ivx.state.zones[0].name, celsius: 21}).then(said => { if (!said.done) throw 0 })"));
    std::puts("PASS SP-06 no window, dialog, download, other address or permission; the page is where it was and goes on");

    // ---- What would open the engine again: a proxy that it is given, and a host that is more than a name.
    const auto given = qgetenv("QTWEBENGINE_CHROMIUM_FLAGS");
    for (const char* more : {" --proxy-server=http://127.0.0.1:9", " --no-proxy-server", " --proxy-pac-url=http://127.0.0.1/x"}) {
        qputenv("QTWEBENGINE_CHROMIUM_FLAGS", given + more);
        CHECK(rig.startCore() && !rig.show(air, "full") && rig.core->ask("show test-air full").contains("no page is shown") && Rig::renderers().isEmpty());
    }
    qputenv("QTWEBENGINE_CHROMIUM_FLAGS", given);
    for (const char* host : {"a;*", "*", "*.", "*.com", "*.co", "a b.example", "<-loopback>", "a.example/", "a.example:443", "a,EXCLUDE b", "a.example\n", ""}) CHECK(!ivx::plainHost(host));
    for (const char* host : {"listed.example", "*.wide.example", "de1.api.radio-browser.info"}) CHECK(ivx::plainHost(host));
    QFile yaml(rig.root + "/plugins/test-air/plugin.yaml");
    CHECK(yaml.open(QIODevice::ReadOnly));
    const auto good = yaml.readAll();
    yaml.close();
    CHECK(write(yaml.fileName(), QByteArray(good).replace("listed.example,", "\"a;*\",")) && ivx::readPlugin(rig.root + "/plugins/test-air").outcome == ivx::PluginRead::Refused);
    CHECK(write(yaml.fileName(), good));
    std::puts("PASS SP-09 with a proxy of somebody's no page is shown at all, and what is not a host's name goes into no argument");

    // ---- The log.
    CHECK(anew());
    // A page that asks without end, and beside it the other page's lines still come.
    js("counter", "(Promise.allSettled(Array.from({length: 300}, (_, i) => fetch('https://loop.example/' + i))).then(() => globalThis.looped = 1), 1)");
    CHECK(Rig::wait([&] { return js("counter", "globalThis.looped") == "1"; }, 15000));
    const QByteArray looping = "the page counter asked for https://loop.example: refused";
    CHECK(rig.core->logs(looping) == 20);
    CHECK(refused("reach('https://unlisted.example/private-path')") && line("https://unlisted.example") && !secret());
    CHECK(Rig::wait([&] { return rig.core->logs("the page counter: 280 more requests refused within a minute") == 1; }, 70000) && rig.core->logs(looping) == 20);
    std::puts("PASS SP-07 one line for each refused request, with whose page, the scheme and the host alone; 300 at once are 20 lines and a number");
    CHECK(rig.supervisor->end());
    return 0;
}
