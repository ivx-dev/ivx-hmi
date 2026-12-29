// The car's marketplace in Nina Live's settings page: the three faults seen in a test guest on 26 December 2026 (base
// 20261226195736, s-854bd641). Run by hand, not in CI (revisor, 26 Dec: "Don't add tests for CI yet"):
//     scripts/bazel test //tests/node-plugin:settings_market_manual_test
// The pictures are in the test's outputs (bazel-testlogs/.../test.outputs).
#include "Rig.h"
#include <QImage>
#include <QJsonArray>
#include <mutex>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <thread>

// ivx-plugind's place (market/README.md; its own rules are //tests/market's): what it tells is the test's, and what it is asked is kept.
struct Market {
    QByteArray folder = "/tmp/ivx-market-XXXXXX";  // short: it is a socket's name
    int fd = -1;
    std::mutex mutex;
    QJsonObject now{{"there", false}};
    QJsonObject refuse;  // what the next change is answered; else it has begun, and nothing is said
    QStringList asked;
    std::vector<int> open;
    std::atomic<bool> end = false;
    std::thread thread;
    Market() {
        Rig::need(::mkdtemp(folder.data()) != nullptr);
        sockaddr_un at{};
        at.sun_family = AF_UNIX;
        qstrcpy(at.sun_path, (folder + "/s").constData());
        fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        Rig::need(::bind(fd, reinterpret_cast<const sockaddr*>(&at), sizeof at) == 0 && ::listen(fd, 8) == 0);
        qputenv("IVX_PLUGIND", folder + "/s");
        thread = std::thread([this] {
            while (!end) {
                pollfd on{fd, POLLIN, 0};
                if (::poll(&on, 1, 100) != 1) continue;
                const int one = ::accept(fd, nullptr, nullptr);
                char line[256];
                const auto n = ::read(one, line, sizeof line);
                const auto what = QJsonDocument::fromJson(QByteArray(line, std::max<ssize_t>(n, 0))).object();
                const std::lock_guard lock(mutex);
                const bool reads = what["do"] == "now";
                if (!reads) asked << what["do"].toString() + " " + what["name"].toString();
                if (!reads && refuse.isEmpty()) {
                    open.push_back(one);  // it is at it
                    now["doing"] = QJsonObject{{"what", what["do"]}, {"name", what["name"]}};
                    continue;
                }
                const auto text = QJsonDocument(reads ? now : std::exchange(refuse, {})).toJson(QJsonDocument::Compact) + "\n";
                (void)!::write(one, text.constData(), size_t(text.size()));
                ::close(one);
            }
        });
    }
    ~Market() {
        end = true;
        thread.join();
        ::close(fd);
        for (int one : open) ::close(one);
        QDir(folder).removeRecursively();
    }
    void tell(const QJsonObject& more) {
        const std::lock_guard lock(mutex);
        for (const auto& key : more.keys()) now[key] = more[key];
    }
    void did(bool done, const char* said) {  // it is at it no more
        const std::lock_guard lock(mutex);
        auto last = now.take("doing").toObject();
        last["done"] = done;
        last["said"] = said;
        now["last"] = last;
    }
    QString all() {
        const std::lock_guard lock(mutex);
        return asked.join('|');
    }
};

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Market shop;
    Rig rig(argc, argv);
    auto& mine = rig.plugin("settings");
    CHECK(rig.start() && rig.show(mine, "settings"));
    auto& core = *rig.core;
    const auto js = [&](const QString& what) { return core.ask("page settings " + what); };
    const auto says = [&](const QString& what, const QString& want, int ms = 15000) {
        const bool so = rig.wait([&] { return js(what) == want; }, ms);
        if (!so) qCritical() << what << js(what);
        return so;
    };
    const auto pause = [&](int ms) { rig.wait([] { return false; }, ms); };
    const auto grab = [&](const char* name) { return core.ask(QString("grab settings ") + name) == "ok"; };
    // The car's middle, as on the screen there.
    CHECK(core.ask("size settings 960 338") == "ok");
    const auto offer = [](const char* name, const char* version) { return QJsonObject{{"name", name}, {"category", "services/information"}, {"about", "the news, as they publish it"}, {"version", version}}; };
    shop.tell({{"there", true}, {"valid", true}, {"number", 1}, {"plugins", QJsonArray{offer("feeds", "0.1.0")}}});
    js("(location.reload(), 1)");
    const QString again = "(globalThis.told = name => (t => t && t.innerText.replace(/\\s+/g, ' ').trim())(document.querySelector(`[data-tile=\"${name}\"]`)),"
       " globalThis.go = name => (b => b ? (b.click(), 'there') : 'none')([...document.querySelectorAll('#subjects button')].find(b => b.ariaLabel === name)),"
       " globalThis.press = words => (b => b ? (b.click(), 'pressed') : 'none')([...document.querySelectorAll('#card button')].find(b => b.innerText.trim() === words)), !!document.querySelector('#subjects button'))";
    // Opened, the Marketplace asks for its list by itself, once in a while: told, it is there.
    const auto asks = [&] { return shop.all().count("refresh "); };
    CHECK(rig.wait([&] { return js(again) == "true" && js("go('Marketplace')") == "there" && js("told('feeds')") != "undefined"; }, 20000));
    CHECK(says("told('feeds')", "Services Feeds The news, as they publish it Install") && rig.wait([&] { return asks() == 1; }));
    shop.did(true, "the marketplace is up to date");
    CHECK(says("document.querySelector('.head').innerText.includes('Checked just now')", "true"));
    pause(500);

    // A: "Check again", and the listing has another number and another version: it is there at once, on the page and in its picture.
    CHECK(grab("a-before") && says("press('Check again')", "pressed") && rig.wait([&] { return asks() == 2; }));
    shop.tell({{"number", 2}, {"plugins", QJsonArray{offer("feeds", "0.2.0"), offer("tides", "1.0.0")}}});
    shop.did(true, "the marketplace is up to date");
    CHECK(says("told('tides')", "Services Tides The news, as they publish it Install") && says("document.querySelector('.head').innerText.includes('2 you can install · Checked just now')", "true"));
    CHECK(grab("a-after"));
    std::puts("PASS SM-01 after Check again what the marketplace has now is there, and it says so");

    // B: nobody looks at the page and its process has much: IVI Core ends it (WebPages.cpp, "a new one"). On the car the page,
    // loaded again a second later while nobody saw it (Page.qml), stayed blank when it was shown (a test guest, 26 Dec 2026).
    // So it is loaded again when it is seen, and not before: no renderer while it is hidden; shown, it is there and drawn.
    const auto uses = [&] { return Rig::run("/bin/sh", {"-c", "grep RssAnon /proc/" + Rig::renderers().value(0) + "/status | tr -dc 0-9"}).second.toInt() / 1024; };
    const auto small = uses();
    js("(setTimeout(() => globalThis.eaten = Array.from({length: 14}, () => new Float64Array(1 << 20).fill(1)), 50), 1)");
    CHECK(rig.wait([&] { return uses() > 105; }, 10000));
    std::printf("SEE B the pages' process: %d MiB of its own, then %d\n", small, uses());
    const auto large = Rig::renderers();
    CHECK(core.ask("hide settings") == "ok");
    CHECK(rig.wait([&] { return Rig::renderers() != large; }, 20000));      // renewed by IVI Core
    pause(5000);
    const auto unseen = Rig::renderers();
    std::printf("SEE B renderers 5 s after the renewal, the page hidden: %d\n", int(unseen.size()));
    CHECK(unseen.isEmpty());
    CHECK(core.ask("unhide settings") == "ok");
    for (const int at : {1, 3, 8}) {
        pause(at == 1 ? 1000 : at == 3 ? 2000 : 5000);
        CHECK(grab(QString("b-shown-%1s").arg(at).toUtf8()));
    }
    CHECK(says(again, "true") && says("go('Marketplace')", "there") && says("told('feeds') !== undefined", "true") && says("typeof eaten", "undefined"));
    CHECK(rig.wait([&] { return asks() == 3; }));  // it is another page, and asks for itself
    shop.did(true, "the marketplace is up to date");
    const QImage seen(qEnvironmentVariable("OUT") + "/b-shown-8s.png");
    int colours = 0;
    {
        QSet<QRgb> found;
        for (int y = 0; y < seen.height(); y += 7)
            for (int x = 0; x < seen.width(); x += 7) found.insert(seen.pixel(x, y));
        colours = int(found.size());
    }
    std::printf("SEE B colours in the picture 8 s after it is shown again: %d\n", colours);
    CHECK(colours > 50);
    std::puts("PASS SM-03 renewed while nobody looked, the page is loaded again when it is seen, not before; then it is drawn, with its rows");
    // C: Install, and the plugin's own tile says what goes on, then what came of it.
    CHECK(says("[...document.querySelectorAll('.tile .btn')].some(b => b.disabled)", "false") && says("press('Install')", "pressed") && rig.wait([&] { return shop.all().endsWith("install feeds"); }));
    CHECK(says("told('feeds').startsWith('Installing…')", "true", 8000));
    CHECK(grab("c-installing"));
    shop.did(false, "refused: it is not signed by this fleet's release key");
    CHECK(says("told('feeds').includes('Refused: it is not signed by this fleet\\'s release key.')", "true", 8000));
    CHECK(js("told('feeds').endsWith(' Install')") == "true");
    CHECK(grab("c-refused"));
    std::puts("PASS SM-02 Install: the tile says that it is installing, then the reason it was refused");

    // D: a plugin that is only offered has its small picture on the page: its address in the answer, and the bytes of the listing there.
    QByteArray picture = "RIFF....WEBPVP8X....";
    for (int one : {0, 0, 0, 0, 127, 0, 0, 127, 0, 0}) picture += char(one);
    auto seen_there = offer("tides", "1.0.0");
    seen_there["title"] = "High tides";
    seen_there["avatar"] = QString::fromLatin1(picture.toBase64());
    shop.tell({{"plugins", QJsonArray{seen_there, offer("chess", "1.0.0")}}});
    js("(ivx.call('market').then(async a => { const [one, two] = a.offers, got = await fetch(one.avatar).catch(() => null);"
       " globalThis.pictures = [one.title, two.title ?? 'none', one.avatar, two.avatar ?? 'none', got && (await got.arrayBuffer()).byteLength].join('|') }), 1)");
    CHECK(says("globalThis.pictures", "High tides|none|/-/avatar/tides?1.0.0|none|30"));
    js("(fetch('/-/face/nobody/face').then(a => a.ok, () => false).then(ok => globalThis.nobody = ok ? 'there' : 'refused'), 1)");
    CHECK(says("globalThis.nobody", "refused"));
    std::puts("PASS SM-04 what the marketplace offers has its name for a person and its small picture on the page, from the listing");

    return 0;
}
