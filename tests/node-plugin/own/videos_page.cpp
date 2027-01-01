// Films of YouTube's in the page of the plugin videos. YouTube is a stand-in here: a server of this test that answers for every
// name, with a player that takes the same commands and tells the same as far as the page asks. All else is real: Theia, IVI
// Core, the engine, the audio service on its simulated sound.
#include "Rig.h"
#include <QRegularExpression>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslKey>
#include <QSslServer>
#include <QSslSocket>

namespace {

// Its frame also tries what it may not do, and says how that went.
const char Player[] = R"(<!doctype html><body style="background: #246"><script>
let state = -1, deaf = true
const tell = more => parent.postMessage(JSON.stringify({event: "infoDelivery", info: {playerState: state, muted: false}, ...more}), "*")
const tried = what => what.then(() => "came", () => "refused")
addEventListener("message", async ({data}) => {
    const {event, func} = JSON.parse(data)
    if (event === "listening" && deaf) {
        deaf = false
        tell({own: await tried(fetch("https://www.youtube-nocookie.com/own")),
              film: await tried(fetch("https://r1.googlevideo.com/film", {mode: "no-cors"})),
              other: await tried(fetch("https://elsewhere.example/", {mode: "no-cors"})),
              core: await tried(fetch("ivx-card://videos/-/call", {method: "POST", body: "{}"}))})
    }
    if (func === "grow") globalThis.much = Array.from({length: 550}, () => new Uint8Array(1 << 20).fill(7))
    if (func === "playVideo") {     // the engine may want a person's finger on the page first: then nothing plays
        const wav = new Uint8Array(844).fill(128)
        wav.set([82,73,70,70,68,3,0,0,87,65,86,69,102,109,116,32,16,0,0,0,1,0,1,0,64,31,0,0,64,31,0,0,1,0,8,0,100,97,116,97,32,3,0,0])
        const sound = new Audio(URL.createObjectURL(new Blob([wav], {type: "audio/wav"})))
        if (await sound.play().then(() => false, e => e.name === "NotAllowedError")) return tell({refused: true})
        state = globalThis.stuck ?? 1       // the server's word: it never comes to play
    }
    if (func === "deaf") globalThis.stubborn = true
    if (func === "cut") {           // as YouTube's told it on 24 December 2026, after 44 s of a film
        state = -1
        return tell({info: {playerState: state, videoData: {title: "Escape Velocity", isPlayable: true, errorCode: "ump.spsrejectfailure"}}})
    }
    if (func === "pauseVideo" && !globalThis.stubborn) state = 2
    if (func) tell({func})
    if (func === "playVideo") parent.postMessage(JSON.stringify({event: "infoDelivery", info: {videoData: {title: "Escape Velocity"}}}), "*")
})
</script>)";

}  // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    // ---- YouTube's stand-in.
    const auto key = rig.root + "/key.pem", cert = rig.root + "/cert.pem";
    CHECK(Rig::run("/usr/bin/openssl", {"req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2", "-subj", "/CN=stand-in", "-keyout", key, "-out", cert}).first == 0);
    QFile keys(key);
    CHECK(keys.open(QIODevice::ReadOnly));
    auto tls = QSslConfiguration::defaultConfiguration();
    tls.setPrivateKey(QSslKey(&keys, QSsl::Rsa));
    tls.setLocalCertificateChain(QSslCertificate::fromPath(cert));
    QSslServer server;
    server.setSslConfiguration(tls);
    QStringList asked;  // HOST PATH
    QByteArray stuck;   // the state in which the next player stays
    QByteArray shows;   // who shows the player
    QObject::connect(&server, &QTcpServer::pendingConnectionAvailable, &server, [&] {
        while (auto* one = server.nextPendingConnection()) {
            const auto answer = [&, one] {
                if (!one->canReadLine()) return;
                const auto in = one->readAll();
                const auto host = in.mid(in.indexOf("\r\nHost: ") + 8);
                asked << host.left(host.indexOf("\r\n")) + " " + in.split(' ').value(1).split('?')[0];
                if (in.startsWith("GET /embed/")) shows = in.contains("\r\nReferer: ") ? in.mid(in.indexOf("\r\nReferer: ") + 11).split('\r')[0] : "nobody";
                const QByteArray body = !in.startsWith("GET /embed/") ? "ok" : stuck.isEmpty() ? Player : QByteArray("<!doctype html><script>stuck = " + stuck + "</script>") + Player;
                one->write("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                one->disconnectFromHost();
            };
            QObject::connect(one, &QTcpSocket::readyRead, one, answer);
            QObject::connect(one, &QTcpSocket::disconnected, one, &QObject::deleteLater);
            answer();
        }
    });
    CHECK(server.listen(QHostAddress::LocalHost));
    qputenv("QTWEBENGINE_CHROMIUM_FLAGS", "--ignore-certificate-errors --host-resolver-rules=\"MAP * 127.0.0.1:" + QByteArray::number(server.serverPort()) + "\"");
    qunsetenv("IVX_PAGES_ADDRESS");

    auto& mine = rig.plugin("videos");
    const auto films = rig.root + "/plugins/videos/web/films.json";
    // The page's long waits are a quarter as long here, in this test's copy. Each is named as the car has it: who changes one there
    // changes it here.
    const auto page = rig.root + "/plugins/videos/web/film.js";
    QFile script(page);
    CHECK(script.open(QIODevice::ReadOnly));
    auto code = QString::fromUtf8(script.readAll());
    for (const auto& [wait, times] : {std::pair{"Date.now() - wish > 8000", 1}, {"Date.now() - begun > 15000", 1}, {"Date.now() - asked > 10000", 1}, {"Date.now() - said > 10000", 1}}) {
        CHECK(code.count(wait) == times);
        const auto ms = QString(wait).section(' ', -1);
        code.replace(wait, QString(wait).replace(ms, QString::number(ms.toInt() / 4)));
    }
    CHECK(QFile::remove(page) && write(page, code.toUtf8()));
    // and a player that does not answer: said after First, asked again after Again more (ask.js, 1 January 2027)
    const auto deaf = rig.root + "/plugins/videos/web/ask.js";
    QFile asks(deaf);
    CHECK(asks.open(QIODevice::ReadOnly));
    auto again = QString::fromUtf8(asks.readAll());
    asks.close();
    for (const auto& [wait, ms] : {std::pair{"export const First = ", 15000}, {"export const Again = ", 30000}}) {
        const auto was = QString(wait) + QString::number(ms);
        CHECK(again.count(was) == 1);
        again.replace(was, QString(wait) + QString::number(ms / 4));
    }
    CHECK(QFile::remove(deaf) && write(deaf, again.toUtf8()));
    // The counter becomes a page too.
    const auto other = rig.root + "/plugins/counter/";
    QFile yaml(other + "plugin.yaml");
    CHECK(yaml.open(QIODevice::ReadOnly));
    auto text = QString::fromUtf8(yaml.readAll());
    text.replace(QRegularExpression("\n  qml: [^\n]*"), "\n  web: true").replace("ivx-view/2]", "ivx-view/2, web-view/1]");
    CHECK(QDir().mkpath(other + "web") && write(other + "web/index.html", "<!doctype html><script src='/-/ivx.js'></script>"));
    CHECK(QFile::remove(other + "plugin.yaml") && write(other + "plugin.yaml", text.toUtf8()));
    CHECK(rig.start() && rig.show(mine, "full"));
    const auto js = [&](const QString& what) { return rig.core->ask("page videos " + what); };
    const auto says = [&](const QString& what, const QString& want, int ms = 15000) {
        const bool so = Rig::wait([&] { return js(what) == want; }, ms);
        if (!so) qCritical() << what << js(what) << asked;
        return so;
    };
    const auto line = [&](const QString& words) { return Rig::wait([&] { return rig.core->ask("text videos videos.line") == words; }); };
    CHECK(rig.core->ask("parked yes") == "ok" && line("No film is set up in this car") && js("document.querySelector('nina-video-card') === null") == "true" && asked.isEmpty());
    // Nor can a page ask by itself.
    js("(globalThis.mine = '', fetch('https://www.youtube-nocookie.com/own', {mode: 'no-cors'}).then(() => mine = 'came', () => mine = 'refused'), 1)");
    CHECK(says("mine", "refused") && asked.isEmpty());
    std::puts("PASS VI-01 nobody has said who shows it: that is said, and nobody is asked");

    qputenv("IVX_PAGES_ADDRESS", "https://car.example/");
    QFile::remove(films);
    CHECK(write(films, R"({"playlist": "PLtest", "video": ""})") && rig.startCore() && rig.show(mine, "full"));
    CHECK(line("Films are shown while the car is parked") && js("document.querySelector('iframe, nina-video-card') === null") == "true" && asked.isEmpty());
    js("(globalThis.told = [], addEventListener('message', e => { try { told.push(JSON.parse(e.data)) } catch {} }), 1)");
    CHECK(rig.core->ask("parked yes") == "ok" && says("told.length > 0", "true"));
    CHECK(asked.contains("www.youtube-nocookie.com /embed/videoseries") && shows == "https://car.example/" && line(""));
    std::printf("the player is asked for: %s\n", qPrintable(js("document.querySelector('nina-video-card').shadowRoot.querySelector('iframe').src + ' as ' + navigator.userAgent")));
    std::puts("PASS VI-02 a film is there only while the car is parked, and the player is told who shows it");

    CHECK(says("told[0].own + told[0].film", "camecame") && js("told[0].other + told[0].core") == "refusedrefused");
    js("(globalThis.mine = '', fetch('https://elsewhere.example/', {mode: 'no-cors'}).then(() => mine = 'came', () => mine = 'refused'), 1)");
    CHECK(says("mine", "refused") && std::none_of(asked.begin(), asked.end(), [](const auto& a) { return a.startsWith("elsewhere"); }));
    // Another plugin's page, beside it, reaches none of them.
    CHECK(rig.show(rig.plugin("counter"), "full"));
    CHECK(Rig::wait([&] { return rig.core->ask("page counter globalThis.ivx?.available + document.readyState") == "truecomplete"; }, 15000));  // else the page that comes forgets it
    rig.core->ask("page counter (globalThis.mine = '', fetch('https://www.youtube-nocookie.com/own', {mode: 'no-cors'}).then(() => mine = 'came', () => mine = 'refused'), 1)");
    CHECK(Rig::wait([&] { return rig.core->ask("page counter mine") == "refused"; }));
    // Two of ours in one process, the player in another.
    CHECK(Rig::renderers().size() == 2);
    std::puts("PASS VI-03 the player reaches the plugin's hosts, and neither another nor IVI Core; nor does the page; another plugin's reaches none, and it is in a process apart");

    const QString card = "document.querySelector('nina-video-card')";
    const auto button = [&](const char* f) { return js("(" + card + ".shadowRoot.querySelector('[data-f=" + f + "]').click(), 1)"); };
    const auto number = [&] { return rig.core->see("videos")["state"].toObject()["number"].toInt(); };
    CHECK(js("(r => r.width > 300 && r.height > 200 && r.bottom <= innerHeight)(" + card + ".shadowRoot.querySelector('iframe').getBoundingClientRect())") == "true");
    CHECK(js("(r => r.top >= 0 && r.bottom <= innerHeight)(" + card + ".shadowRoot.querySelector('[data-f=play]').getBoundingClientRect())") == "true");
    std::puts("PASS VI-03b the film and its buttons are on the screen");
    button("play");
    CHECK(says(card + ".playing", "true"));
    Rig::wait([] { return false; }, 3500);  // the page has asked for its turn again meanwhile
    CHECK(number() == 0 && js(card + ".playing") == "true");
    std::puts("PASS VI-04 the person plays it, and it has its turn");

    rig.core->ask("page counter (globalThis.stays = 1)");
    js("(" + card + ".cmd('grow'), 1)");
    CHECK(says("typeof told", "undefined") && says(card + ".playing", "false") && rig.core->ask("page counter stays") == "1");
    CHECK(Rig::wait([] { return Rig::renderers().size() == 2; }));
    js("(globalThis.told = [], addEventListener('message', e => { try { told.push(JSON.parse(e.data)) } catch {} }), 1)");
    std::puts("PASS VI-06 a player that takes too much memory is ended, and comes back; the other pages stay");

    CHECK(says("told.length > 0", "true"));
    button("play");
    CHECK(says(card + ".playing", "true") && rig.core->ask("hide videos") == "ok" && says(card + ".playing", "false"));
    Rig::wait([] { return false; }, 1500);
    CHECK(js(card + ".playing") == "false" && rig.core->ask("show videos full") == "ok" && says(card + ".playing", "true"));
    std::puts("PASS VI-07 the panel is left: the film is paused, it does not go on unseen, and does when it is seen again");

    // In the left pane, in its three sizes, the largest with Nina open and small: the film and its buttons are there whole, and nothing of ours lies over the film.
    CHECK(rig.core->ask("show videos pane") == "ok" && says(card + " !== null", "true"));
    for (const char* size : {"480 400", "640 400", "960 400", "1280 400"}) {
        CHECK(rig.core->ask(QString("size videos ") + size) == "ok" && says(card + " !== null", "true"));
        Rig::wait([] { return false; }, 700);
        rig.core->ask(QString("grab videos videos-pane-") + QString(size).section(' ', 0, 0));
        std::printf("the film in a pane of %s: %s\n", size, qPrintable(js("(r => [r.x, r.y, r.width, r.height, innerWidth, innerHeight].join())(" + card + ".shadowRoot.querySelector('iframe').getBoundingClientRect())")));
        // Its own shape, all the room there is, and the corner of the cross is free of it and of the buttons.
        CHECK(js("(r => Math.abs(r.width * 9 / 16 - r.height) < 1.5 && (r.width >= innerWidth - 1 || r.height >= innerHeight - 1))(" + card + ".shadowRoot.querySelector('iframe').getBoundingClientRect())") == "true");
        CHECK(js("[..." + card + ".shadowRoot.querySelectorAll('iframe, [data-f]')].every(at => (r => r.right <= innerWidth - 40 || r.bottom <= innerHeight - 40)(at.getBoundingClientRect()))") == "true");
        CHECK(js("[..." + card + ".shadowRoot.querySelectorAll('[data-f]')].every(b => (r => !r.width || r.x >= 0 && r.right <= innerWidth && r.bottom <= innerHeight)(b.getBoundingClientRect()))") == "true");
    }
    CHECK(says(card + ".playing", "true") && rig.core->ask("size videos 480 400") == "ok" && js(card + ".playing") == "true");
    CHECK(rig.core->ask("fold videos yes") == "ok" && says(card + ".playing", "false") && rig.core->ask("fold videos no") == "ok" && says(card + ".playing", "true"));
    // Paused by the person, it stays so.
    button("play");
    CHECK(says(card + ".playing", "false") && rig.core->ask("fold videos yes") == "ok" && says("document.hidden", "true") && rig.core->ask("fold videos no") == "ok");
    Rig::wait([] { return false; }, 1500);
    CHECK(js("document.hidden + ' ' + " + card + ".playing") == "false false");
    // Play pressed, at half and at the largest: the signs and the film stay where they are, clear of each other; and they are there
    // again after a line that came and went.
    for (const int wide : {480, 960}) {
        CHECK(rig.core->ask(QString("size videos %1 400").arg(wide)) == "ok" && says("innerWidth", QString::number(wide)));
        const auto cross = [&] { return rig.core->ask("place videos videos.close"); };
        const auto stood = cross(), film = js("innerWidth + ' ' + innerHeight");
        const auto at = stood.split(',');
        CHECK(at.size() == 4 && at[2] == at[3] && at[0].toDouble() + at[2].toDouble() == wide - 1 && at[1].toDouble() + at[3].toDouble() == 399);
        const auto clear = "(r => r.right <= " + at[0] + " || r.bottom <= " + at[1] + ")(" + card + ".shadowRoot.querySelector('iframe').getBoundingClientRect())";
        js("(globalThis.moves = 0, addEventListener('resize', () => ++moves), 1)");
        button("play");
        CHECK(says(card + ".playing", "true") && cross() == stood && js("moves") == "0" && js(clear) == "true");
        js("(ivx.look({line: 'YouTube does not answer'}), 1)");
        CHECK(Rig::wait([&] { return cross() != stood; }));
        js("(ivx.look({line: ''}), 1)");
        if (!Rig::wait([&] { return cross() == stood; }, 3000)) qCritical() << "the cross:" << cross() << "was" << stood;
        CHECK(cross() == stood && says("innerWidth + ' ' + innerHeight", film) && js(clear) == "true");
        button("play");
        CHECK(says(card + ".playing", "false"));
    }
    CHECK(rig.core->ask("size videos 480 400") == "ok" && says("innerWidth", "480"));
    button("play");
    CHECK(says(card + ".playing", "true"));
    std::puts("PASS VI-08 in the left pane the film and its buttons are whole in every size; it plays on when the size changes, never unseen, and goes on when a fold ends that paused it");
    CHECK(rig.core->ask("show videos full") == "ok" && says(card + " !== null", "true"));
    // Opened, as low as in the car: as high as the card, and the cross at the top right is over nothing.
    CHECK(rig.core->ask("size videos 892 322") == "ok" && says("innerWidth + ' ' + innerHeight", "892 322"));
    Rig::wait([] { return false; }, 700);
    rig.core->ask("grab videos videos-open");
    CHECK(js("Math.round(" + card + ".shadowRoot.querySelector('iframe').getBoundingClientRect().height)") == "322");
    CHECK(js("[..." + card + ".shadowRoot.querySelectorAll('iframe, [data-f]')].every(at => (r => r.right <= innerWidth - 56 || r.top >= 56)(at.getBoundingClientRect()))") == "true");
    js("(globalThis.told = [], addEventListener('message', e => { try { told.push(JSON.parse(e.data)) } catch {} }), 1)");

    CHECK(rig.kill(mine) && Rig::wait([&] { return rig.core->see("videos")["available"].toBool(); }));
    CHECK(says("told.length > 0", "true"));
    const auto unseen = [&] { return says("getComputedStyle(" + card + ").visibility", "hidden") && line("Films are shown while the car is parked"); };
    const auto seen = [&] { return says("getComputedStyle(" + card + ").visibility", "visible") && line(""); };
    js("(" + card + ".same = 1)");
    button("play");
    CHECK(says(card + ".playing", "true") && rig.core->ask("parked no") == "ok" && unseen() && says(card + ".playing", "false"));
    Rig::wait([] { return false; }, 2500);
    CHECK(rig.core->ask("parked yes") == "ok" && seen() && says(card + ".playing", "true") && js(card + ".same") == "1");
    // Paused by the person before, it stays so.
    button("play");
    CHECK(says(card + ".playing", "false") && rig.core->ask("parked no") == "ok" && unseen() && rig.core->ask("parked yes") == "ok" && seen());
    Rig::wait([] { return false; }, 1500);
    CHECK(js(card + ".playing") == "false");
    std::puts("PASS VI-05 the car moves: no film is seen or heard; parked again it goes on where it was, if it was playing");
    // Its pane is folded away too: it waits for both, whichever ends first.
    CHECK(rig.core->ask("show videos pane") == "ok" && says(card + " !== null", "true"));
    CHECK(says("told.length > 0", "true"));
    button("play");
    CHECK(says(card + ".playing", "true") && rig.core->ask("parked no") == "ok" && says(card + ".playing", "false") && rig.core->ask("fold videos yes") == "ok" && says("document.hidden", "true"));
    CHECK(rig.core->ask("parked yes") == "ok" && says("getComputedStyle(" + card + ").visibility", "visible"));
    Rig::wait([] { return false; }, 1000);
    CHECK(js(card + ".playing") == "false" && rig.core->ask("fold videos no") == "ok" && says(card + ".playing", "true"));
    // A player that does not pause is ended.
    js("(" + card + ".cmd('deaf'), 1)");
    CHECK(rig.core->ask("parked no") == "ok" && says("document.querySelector('nina-video-card') === null", "true") && line("Films are shown while the car is parked"));
    std::puts("PASS VI-09 folded away while the car moves it waits for both; a player that does not pause is ended");

    // On Home, collapsed: one line and one button, as the radio's; the player over them while a film is on.
    CHECK(rig.core->ask("parked yes") == "ok" && rig.core->ask("show videos card") == "ok" && rig.core->ask("size videos 465 55") == "ok" && rig.core->ask("within videos 300 900") == "ok");
    const auto tall = [&] { return rig.core->ask("tall videos page").toDouble(); };
    CHECK(line("Escape Velocity") && js("!" + card + "?.playing") == "true" && Rig::wait([&] { return tall() < 2; }));
    rig.core->ask("grab videos videos-home-off");
    CHECK(Rig::wait([&] { return rig.core->ask("press videos videos.act") == "ok"; }) && says(card + " !== null && " + card + ".playing", "true") && line("Escape Velocity") && tall() == 200);
    CHECK(js("(r => [r.width, r.height].join())(" + card + ".shadowRoot.querySelector('iframe').getBoundingClientRect())") == "356,200");
    CHECK(js("[..." + card + ".shadowRoot.querySelectorAll('[data-f]')].every(b => !b.offsetParent)") == "true");
    Rig::wait([] { return false; }, 700);
    rig.core->ask("grab videos videos-home-on");
    js("(" + card + ".same = 1)");
    // Scrolled away, and hidden as by an opened card: paused, and on again when it is seen.
    CHECK(rig.core->ask("scroll videos 280") == "ok" && says(card + ".playing", "false") && tall() == 200);
    CHECK(rig.core->ask("scroll videos 0") == "ok" && says(card + ".playing", "true"));
    // Cut off by a person's scroll, a little or nearly all of it: paused, and Home stays where the hand left it; whole again it goes on.
    js("(() => { const card = " + card + ", cmd = card.cmd; card.pauses = 0; card.cmd = (what, ...more) => { card.pauses += what === 'pauseVideo'; return cmd.call(card, what, ...more) } })()");
    for (const char* by : {"20", "190"}) {
        CHECK(rig.core->ask(QString("scroll videos ") + by) == "ok" && says(card + ".playing", "false"));
        Rig::wait([] { return false; }, 2500);
        CHECK(rig.core->ask("scrolled videos") == by && js(card + ".playing") == "false");
        CHECK(rig.core->ask("scroll videos 0") == "ok" && says(card + ".playing", "true"));
    }
    // At Home's end, where the last line of 55 stands under it with a gap of 10 in a page of 323, all of the player is seen.
    CHECK(rig.core->ask("tall videos videos.head").toDouble() <= 323 - 65 + 5);
    // While it waits, cut off, its button says what a press does: in view it goes on. One more press puts it away.
    CHECK(rig.core->ask("scroll videos 100") == "ok" && says(card + ".playing", "false") && Rig::wait([&] { return rig.core->ask("sign videos videos.act") == "play"; }));
    CHECK(rig.core->ask("press videos videos.act") == "ok" && Rig::wait([&] { return rig.core->ask("scrolled videos") == "0"; }) && says(card + ".playing", "true"));
    CHECK(Rig::wait([&] { return rig.core->ask("sign videos videos.act") == "pause"; }) && tall() == 200);
    // Scrolled away it is paused and left there; who goes elsewhere and comes Home again finds it in view, and it goes on.
    CHECK(rig.core->ask("scroll videos 280") == "ok" && says(card + ".playing", "false"));
    Rig::wait([] { return false; }, 2500);
    CHECK(rig.core->ask("scrolled videos") == "280" && rig.core->ask("hide videos") == "ok" && rig.core->ask("unhide videos") == "ok");
    CHECK(Rig::wait([&] { return rig.core->ask("scrolled videos") == "0"; }, 1500) && says(card + ".playing", "true"));
    // But not away from where the dial stands.
    CHECK(rig.core->ask("mark videos yes") == "ok" && rig.core->ask("scroll videos 20") == "ok" && rig.core->ask("hide videos") == "ok" && rig.core->ask("unhide videos") == "ok");
    Rig::wait([] { return false; }, 2500);
    CHECK(rig.core->ask("scrolled videos") == "20" && js(card + ".playing") == "false");
    CHECK(rig.core->ask("mark videos no") == "ok" && rig.core->ask("scroll videos 0") == "ok" && says(card + ".playing", "true"));
    CHECK(rig.core->ask("hide videos") == "ok" && says(card + ".playing", "false"));
    CHECK(rig.core->ask("unhide videos") == "ok" && says(card + ".playing", "true"));
    CHECK(rig.core->ask("parked no") == "ok" && says(card + ".playing", "false") && line("while the car is parked") && rig.core->ask("press videos videos.act") == "not to be pressed" && Rig::wait([&] { return tall() < 2; }));
    CHECK(rig.core->ask("parked yes") == "ok" && says(card + ".playing", "true") && Rig::wait([&] { return tall() == 200; }));
    // Put away: the line again, and the same film goes on.
    CHECK(rig.core->ask("press videos videos.act") == "ok" && says(card + ".playing", "false") && Rig::wait([&] { return tall() < 2; }));
    Rig::wait([] { return false; }, 1500);
    CHECK(js(card + ".playing") == "false" && rig.core->ask("press videos videos.act") == "ok" && says(card + ".playing", "true") && js(card + ".same") == "1" && Rig::wait([&] { return tall() == 200; }));
    // The page is moved (the one page of a plugin): the same film plays on, in the panel's shape, and in the card's again.
    js("(ivx.told({kind: 'full'}), 1)");
    CHECK(js(card + ".same + ' ' + " + card + ".playing + ' ' + " + card + ".hasAttribute('small')") == "1 true false" && Rig::wait([&] { return rig.core->ask("press videos videos.act") != "ok"; }));
    js("(ivx.told({kind: 'card'}), 1)");
    CHECK(Rig::wait([&] { return tall() == 200; }) && line("Escape Velocity"));
    Rig::wait([] { return false; }, 1000);
    CHECK(js(card + ".same + ' ' + " + card + ".playing") == "1 true");
    // Moved by IVI Core, as when it is opened from its card: the player of before, which was asked for once, and playing.
    js("(" + card + ".pauses = 0, 1)");
    const auto players = asked.count("www.youtube-nocookie.com /embed/videoseries");
    for (const char* kind : {"full", "pane", "card", "pane", "full", "card"}) {
        CHECK(rig.core->ask(QString("show videos ") + kind) == "ok" && says("ivx.kind", kind));
        CHECK(rig.core->ask(QString(kind) == "card" ? "size videos 465 55" : "size videos 892 322") == "ok");
        if (QString(kind) == "card") CHECK(rig.core->ask("within videos 300 900") == "ok" && Rig::wait([&] { return tall() == 200; }));
        else CHECK(says("innerHeight", "322"));
        Rig::wait([] { return false; }, 1000);
        CHECK(js(card + ".same + ' ' + " + card + ".playing + ' ' + " + card + ".hasAttribute('small')") == QString("1 true ") + (QString(kind) == "card" ? "true" : "false"));
    }
    // As the System UI does it: the page is hidden for a moment on the way, and that is not left.
    for (const char* move : {"full", "card", "pane 60", "card 60", "full 60", "pane"}) {
        js("(globalThis.paused = 0, addEventListener('message', () => paused += !" + card + ".playing), 1)");
        CHECK(rig.core->ask(QString("move videos ") + move) == "ok" && says("ivx.kind", QString(move).section(' ', 0, 0)));
        Rig::wait([] { return false; }, 1500);
        const auto so = js("[document.hidden, " + card + ".same, " + card + ".playing, paused].join()");
        if (so != "false,1,true,0") qCritical() << move << so;
        CHECK(so == "false,1,true,0");
    }
    CHECK(asked.count("www.youtube-nocookie.com /embed/videoseries") == players && js(card + ".pauses") == "0");  // nor a gap in its sound
    CHECK(rig.core->ask("show videos card") == "ok" && rig.core->ask("size videos 465 55") == "ok" && rig.core->ask("within videos 300 900") == "ok" && Rig::wait([&] { return tall() == 200; }));
    CHECK(rig.core->ask("hide videos") == "ok" && says(card + ".playing", "false"));     // and this one is
    CHECK(rig.core->ask("unhide videos") == "ok");
    // Its pane is closed while another page covers Home: no frame has it (Settings), or its card has it and nobody sees that.
    for (const char* then : {"", "move videos card covered"}) {
        CHECK(rig.core->ask("show videos pane") == "ok" && rig.core->ask("size videos 480 400") == "ok" && says(card + ".playing", "true"));
        js("(globalThis.left = Date.now(), globalThis.quiet = 0, setInterval(() => { if (!quiet && !" + card + ".playing) quiet = Date.now() }, 100), 1)");
        CHECK(rig.core->ask("leave videos") == "ok" && (!*then || rig.core->ask(then) == "ok"));
        Rig::wait([] { return false; }, 5000);
        CHECK(rig.core->ask("move videos card covered") == "ok");
        const auto after = js("quiet && quiet - left").toInt();
        if (!after || after > 3000) qCritical() << "it plays on:" << then << after << js("[document.hidden, ivx.kind, ivx.seen, ivx.folded].join()");
        CHECK(after && after < 3000);
    }
    CHECK(rig.core->ask("show videos card") == "ok" && rig.core->ask("size videos 465 55") == "ok" && rig.core->ask("within videos 300 900") == "ok" && says(card + ".playing", "true"));
    std::puts("PASS VI-10 collapsed on Home: one button, the player over the line while a film is on; unseen it is paused, and goes on when seen");

    // Behind an opened card it waits with its turn of the sound. The radio takes that: the film is put away and stays so.
    CHECK(rig.core->ask("hide videos") == "ok" && says(card + ".playing", "false"));
    Rig::wait([] { return false; }, 3500);     // longer than the page is silent
    CHECK(rig.core->ask("unhide videos") == "ok" && says(card + ".playing", "true") && rig.core->ask("hide videos") == "ok" && says(card + ".playing", "false"));
    const int orders = number();
    rig.audio->tell("take");
    CHECK(Rig::wait([&] { return number() > orders; }) && rig.core->ask("unhide videos") == "ok");
    Rig::wait([] { return false; }, 2000);
    CHECK(js(card + ".playing") == "false" && Rig::wait([&] { return tall() < 2; }) && rig.core->ask("press videos videos.act") == "ok" && says(card + ".playing", "true"));
    // The same of one that was opened and is on Home again.
    CHECK(rig.core->ask("show videos full") == "ok" && rig.core->ask("hide videos") == "ok" && says(card + ".playing", "false"));
    const int more = number();
    rig.audio->tell("take");
    CHECK(Rig::wait([&] { return number() > more; }) && rig.core->ask("show videos card") == "ok" && rig.core->ask("within videos 300 900") == "ok");
    Rig::wait([] { return false; }, 2000);
    CHECK(js(card + ".playing") == "false" && Rig::wait([&] { return tall() < 2; }));
    std::puts("PASS VI-11 while it waits unseen another takes the sound: it does not take it back");

    // A player that knows its film and stays black, or loads for ever: it is loaded once more, and no oftener by itself.
    const auto loads = [&] { return asked.count("www.youtube-nocookie.com /embed/videoseries"); };
    CHECK(rig.startCore() && rig.core->ask("parked yes") == "ok" && rig.core->ask("show videos card") == "ok" && rig.core->ask("size videos 465 55") == "ok" && rig.core->ask("within videos 300 900") == "ok");
    stuck = "3";
    const auto before = loads();
    CHECK(Rig::wait([&] { return rig.core->ask("press videos videos.act") == "ok"; }));
    CHECK(Rig::wait([&] { return loads() == before + 1; }));
    CHECK(Rig::wait([&] { return js(card + ".shadowRoot.querySelector('iframe') !== null") == "true"; }));
    stuck.clear();
    CHECK(line("loading…") && Rig::wait([&] { return loads() == before + 2; }, 20000) && says(card + ".playing", "true") && line("Escape Velocity"));
    rig.core.reset();
    CHECK(rig.startCore() && rig.core->ask("parked yes") == "ok" && rig.core->ask("show videos card") == "ok" && rig.core->ask("size videos 465 55") == "ok" && rig.core->ask("within videos 300 900") == "ok");
    stuck = "-1";
    const auto first = loads();
    CHECK(Rig::wait([&] { return rig.core->ask("press videos videos.act") == "ok"; }) && Rig::wait([&] { return loads() == first + 2; }, 20000));
    // put away, nothing asks again: the line says what helps (revisor, 1 January 2027: it stood after YouTube was back)
    CHECK(Rig::wait([&] { return rig.core->ask("text videos videos.line") == "YouTube did not answer: press play to try again"; }, 20000));
    CHECK(rig.core->ask("sign videos videos.act") == "play" && Rig::wait([&] { return tall() < 2; }));
    Rig::wait([] { return false; }, 4000);
    CHECK(loads() == first + 2 && rig.core->ask("text videos videos.line") == "YouTube did not answer: press play to try again");
    stuck.clear();
    CHECK(rig.core->ask("press videos videos.act") == "ok" && Rig::wait([&] { return loads() == first + 3; }, 20000) && says(card + ".playing", "true"));
    std::puts("PASS VI-12 a player that stays black is loaded once more; if that does not help it is said, and the next press tries again");
    // YouTube ends a film that plays: no black picture stays, it is said, nothing is loaded by itself, and a press plays it anew.
    const auto cut = loads();
    js("(" + card + ".cmd('cut'), 1)");
    CHECK(line("YouTube stopped the film") && rig.core->ask("sign videos videos.act") == "play" && Rig::wait([&] { return tall() < 2; }));
    Rig::wait([] { return false; }, 4000);
    CHECK(loads() == cut && line("YouTube stopped the film"));
    CHECK(rig.core->ask("press videos videos.act") == "ok" && says(card + "?.playing", "true") && loads() == cut + 1 && line("Escape Velocity"));
    CHECK(rig.core->ask("show videos full") == "ok" && rig.core->ask("size videos 940 323") == "ok" && says(card + ".playing", "true"));
    js("(" + card + ".cmd('cut'), 1)");
    CHECK(line("YouTube stopped the film") && says(card + "?.playing", "false") && Rig::wait([&] { return loads() == cut + 2; }));
    Rig::wait([] { return false; }, 4000);
    CHECK(loads() == cut + 2 && js(card + ".playing") == "false");
    std::puts("PASS VI-13 a film that YouTube ends in the middle: that is said, no black player stays, and a press plays it anew");
    CHECK(rig.supervisor->end());
    return 0;
}
