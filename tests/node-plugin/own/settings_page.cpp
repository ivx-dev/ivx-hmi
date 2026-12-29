// Nina Live's own settings page in the car, not a byte of it changed, over a node that stands in for hers. All else is real:
// Theia, IVI Core, the engine.
#include "Rig.h"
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
                if (!reads) asked << what["do"].toString() + " " + what[what.contains("server") ? "server" : "name"].toString();
                // The development door, as ivx-plugind keeps it: where it has the door, what it took is told from now on.
                if (what["do"] == "source" && now.contains("source") && refuse["done"] == true) {
                    now["source"] = QJsonObject{{"server", what["server"]}, {"number", 0}, {"valid", false}};
                    now["last"] = QJsonObject{{"what", "source"}, {"name", ""}, {"done", true}, {"said", refuse["said"]}};
                }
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
    const auto says = [&](const QString& what, const QString& want) {
        const bool so = rig.wait([&] { return js(what) == want; }, 15000);
        if (!so) qCritical() << what << js(what);
        return so;
    };
    CHECK(core.ask("size settings 1280 340") == "ok");
    const QString card = "document.querySelector('nina-settings-card')?.shadowRoot?.querySelector('%1')";
    const auto part = [&](const char* name, const char* of) { return card.arg(name) + "?." + of; };
    const QString shown = "[...document.querySelector('section.page.on').children].filter(c => c.checkVisibility()).map(c => c.localName.replace(/^(nina|ivx)-|-card$/g, '') + (c.dataset.plugin ? ':' + c.dataset.plugin : '')).join()";
    CHECK(says(part(".persona", "options.length"), "2") && js(part(".dndw", "checked")) == "false");
    CHECK(says(shown, "plugins,persona,settings,bubble,appearance,software"));
    // One that comes later has its card then: Live makes it as the page begins, so the page begins again.
    CHECK(rig.show(rig.plugin("counter"), "full") && core.ask("hide counter") == "ok");
    CHECK(says(shown, "plugins,persona,settings,bubble,plugin-settings:counter,appearance,software"));
    CHECK(says(part(".persona", "options.length"), "2"));
    CHECK(js("location.pathname + location.search") == "/live/side.html?page=settings" && js("document.querySelector('nav').checkVisibility()") == "false");
    CHECK(js("document.querySelector('section.page.on').children.length") == "11");  // Live has made its own too; they are not shown
    CHECK(js("innerWidth + ' ' + innerHeight") == "1280 340" && js("(p => p.scrollHeight > p.clientHeight && getComputedStyle(p).overflowY)(document.querySelector('section.page.on'))") == "auto");
    CHECK(js("Object.keys(__ninaStreams).length") == "1" && js("__ninaStreams[location.origin] === __ninaTransport.stream()") == "true");
    CHECK(says(card.arg(".bg img") + "?.naturalWidth > 0", "true") && js(card.arg(".icon ha-icon") + "?.querySelector('svg') !== null") == "true");
    rig.wait([] { return false; }, 2500);  // its picture comes up
    CHECK(core.ask("grab settings nina-settings") == "ok");
    // In three groups, as the top bar's Settings menu says; told of none, all of them. Google's settings are Nina's.
    js("(globalThis.google = Object.assign(document.createElement('div'), {id: 'config-google', textContent: 'Google'}), google.dataset.plugin = 'google',"
       " document.querySelector('section.page.on').append(google), 1)");
    CHECK(core.ask("view settings nina") == "ok" && says(shown, "persona,settings,bubble,div:google"));
    CHECK(core.ask("view settings plugins") == "ok" && says(shown, "plugins,plugin-settings:counter"));
    CHECK(core.ask("view settings system") == "ok" && says(shown, "appearance,software"));
    // Configure leads to the card in whichever group it is, by the shell's word and by Live's own button, and asks as often as it is pressed.
    for (int twice = 0; twice < 2; ++twice) {
        js("(ivx.pointed({name: 'counter'}), 1)");
        CHECK(says("ivx.view", "plugins") && says("document.querySelector('#config-counter').classList.contains('configure')", "true"));
        js("(google.classList.add('configure'), document.body.click(), 1)");
        CHECK(says("ivx.view", "nina") && says(shown, "persona,settings,bubble,div:google"));
        js("(google.classList.remove('configure'), 1)");
    }
    js("(google.remove(), 1)");
    CHECK(core.ask("view settings") == "ok" && says(shown, "plugins,persona,settings,bubble,plugin-settings:counter,appearance,software"));
    std::puts("PASS NS-29 the settings in three groups, Nina with Google's, Plugins, System; Configure goes to the group that has the card");
    std::puts("PASS NS-01 Live's own page, its cards in Live's order; its tabs and a host's cards are not shown");

    // Day and night (ivx-docs IVX-HMI-DAY v0.1 §4, §6): the page is told the mode as the room; ivx.js puts it on the root with its
    // color-scheme and the car's variables, and Live's cards follow them (live-look.js). Her settings card shows her picture whole,
    // nothing over it (the owner, 28 December 2026): its words are light with a dark halo in both modes, measured against the
    // picture's own mean colour; a field in it keeps the mode's words, on its own fill.
    js("(globalThis.contrast = (a, b) => { const lum = ([r, g, b]) => [r, g, b].map(v => v / 255).map(v => v <= .04045 ? v / 12.92 : ((v + .055) / 1.055) ** 2.4)"
       ".reduce((s, v, i) => s + v * [.2126, .7152, .0722][i], 0); const [x, y] = [lum(a), lum(b)].sort((p, q) => q - p); return (x + .05) / (y + .05) }, 1)");
    js("(globalThis.colour = s => { const n = s.match(/[\\d.]+/g).map(Number); return s.startsWith('color(') ? [n[0] * 255, n[1] * 255, n[2] * 255, n[3] ?? 1] : [n[0], n[1], n[2], n[3] ?? 1] }, 1)");
    js("(globalThis.over = (top, under) => top.slice(0, 3).map((v, i) => top[3] * v + (1 - top[3]) * under[i]), 1)");
    js("(globalThis.mean = img => { const c = document.createElement('canvas'); c.width = c.height = 64; const p = c.getContext('2d'); p.drawImage(img, 0, 0, 64, 64);"
       " const d = p.getImageData(0, 0, 64, 64).data, s = [0, 0, 0]; for (let i = 0; i < d.length; i += 4) for (let k = 0; k < 3; k++) s[k] += d[i + k]; return s.map(v => v / (64 * 64)) }, 1)");
    // over her picture: the title, the sub, the words; what is drawn over the picture; the halo; a field's words
    js("(globalThis.measure = tag => { const r = document.querySelector(tag).shadowRoot, css = e => getComputedStyle(e);"
       " const picture = r.querySelector('.bg img.nina-shown'); if (!picture) return 'not measured: no picture shown';"
       " const scene = mean(picture), title = colour(css(r.querySelector('.title')).color), sub = colour(css(r.querySelector('.sub')).color),"
       " text = colour(css(r.querySelector('.content')).color), field = r.querySelector('input, select');"
       " return [contrast(title, scene), contrast(sub, scene), contrast(text, scene)].map(v => v.toFixed(2)).join(' ') + ' | ' + css(r.querySelector('.bg'), '::after').backgroundImage"
       " + ' | ' + css(r.querySelector('.title')).textShadow + ' | ' + css(r.querySelector('.title')).color + ' | ' + (field ? css(field).color : 'no field') }, 1)");
    const QString root = "[ivx.mode, document.documentElement.dataset.mode, getComputedStyle(document.documentElement).colorScheme, getComputedStyle(document.documentElement).getPropertyValue('--ivx-bg').trim()].join(' ')";
    const auto measured = [&](const QString& fieldWords) {
        const auto m = js("measure('nina-settings-card')").split(" | ");
        qInfo() << "over her picture (title, sub, words contrast | over it | halo | words | a field's words):" << m;
        const auto ratios = m.value(0).split(' ');
        return m.size() == 5 && ratios.size() == 3 && ratios[0].toDouble() >= 4.5 && ratios[1].toDouble() >= 4.5 && ratios[2].toDouble() >= 4.5
            && m[1] == "none" && m[2].startsWith("rgba(0, 0, 0, 0.65)") && m[3] == "rgb(253, 246, 227)" && (m[4] == fieldWords || m[4] == "no field");
    };
    CHECK(says(root, "night night dark #002b36") && says(card.arg("ha-card") + " && getComputedStyle(" + card.arg("ha-card") + ").color", "rgb(253, 246, 227)"));   // on her picture
    CHECK(measured("rgb(147, 161, 161)"));
    js("(page = document.querySelector('section.page.on'), page.scrollTop = 0, 1)");
    rig.wait([] { return false; }, 300);
    CHECK(core.ask("grab settings nina-settings-night") == "ok");
    CHECK(core.ask("mode day") == "ok" && says(root, "day day light #fdf6e3") && says("getComputedStyle(" + card.arg("ha-card") + ").color", "rgb(253, 246, 227)"));
    CHECK(measured("rgb(7, 54, 66)"));
    rig.wait([] { return false; }, 300);
    CHECK(core.ask("grab settings nina-settings-day") == "ok");
    CHECK(core.ask("mode night") == "ok" && says(root, "night night dark #002b36"));
    std::puts("PASS NS-24 the page follows day and night: ivx.mode, its root's data-mode, color-scheme and variables; her picture whole, its words light with a dark halo in both");

    // A finger scrolls the page itself, and presses nothing.
    js("(globalThis.page = document.querySelector('section.page.on'), globalThis.clicked = 0, addEventListener('click', () => ++clicked, true), 1)");
    // In the screen's pixels: the page is drawn at half its size (NS-28), and its scrollTop is its own.
    js("(globalThis.scrolled = () => page.scrollTop * page.getBoundingClientRect().height / page.clientHeight, 1)");
    CHECK(core.ask("drag settings page 0 -150 600 250") == "ok" && says("scrolled() > 100 && scrolled() < 200", "true") && js("clicked") == "0");
    js("(page.scrollTop = 0, 1)");

    // What Live draws, whole: nothing of a card is taken out, whether she does it here or not.
    js("(globalThis.shown = (card, ...parts) => parts.map(p => +!!document.querySelector(`nina-${card}-card`)?.shadowRoot.querySelector(p)?.checkVisibility()).join(''), 1)");
    CHECK(js("shown('settings', '.persona', '.dndw', '.dndadd', '.greetw', '.save', '.w0', '.reset')") == "1111111");
    CHECK(js("shown('bubble', '.plan', '.hear', '.minus', '.plus', '.d', '.reset')") == "111111");
    CHECK(js("shown('plugins', '.from', '.addmk', '.refresh')") == "111");
    CHECK(js("[...document.querySelectorAll('section.page.on > *')].reduce((n, c) => n + (c.shadowRoot?.querySelectorAll('style').length > 1), 0)") == "0");
    js("(document.querySelector('nina-plugins-card').shadowRoot.querySelector('.refresh').click(), 1)");
    CHECK(says("document.querySelector('nina-plugins-card').shadowRoot.querySelector('.msg').textContent", "not in a car"));
    std::puts("PASS NS-06 every row and button that Live draws is there, and what she does not do here says so in Live's own line");

    js("(globalThis.plugs = document.querySelector('nina-plugins-card').shadowRoot, globalThis.row = name => [...plugs.querySelectorAll('.pl')].find(r => r.querySelector('b').textContent === name),"
       " globalThis.told = name => (r => r && [...r.querySelectorAll('.pill, .what > div, button, .plugsw')].map(e => e.textContent || 'switch').join('|'))(row(name)), 1)");
    CHECK(says("told('counter')", "built in| \u00b7 0.1.0|Configure"));
    CHECK(js("told('settings')") == "built in|Nina's own settings \u00b7 0.1.2" && js("told('recipes').startsWith('installed|')") == "true");
    CHECK(js("[...plugs.querySelectorAll('.br > summary b')].map(b => b.textContent)[0]") == "Skills");
    js("(plugs.querySelectorAll('.br > summary').forEach(s => s.click()), 1)");
    CHECK(says("[...plugs.querySelectorAll('.pl')].every(r => r.checkVisibility())", "true"));
    rig.wait([] { return false; }, 300);
    CHECK(core.ask("grab settings nina-plugins") == "ok");
    std::puts("PASS NS-11 the car's plugins are rows of Live's own, from data: built in, and Configure where a person can set something");

    const QString set = "document.querySelector('#config-counter').shadowRoot.querySelector('%1')";
    js("([...row('counter').querySelectorAll('button')].find(b => b.textContent === 'Configure').click(), 1)");
    CHECK(says("(r => r.top >= 0 && r.bottom <= innerHeight + 1)(document.querySelector('#config-counter').getBoundingClientRect())", "true"));
    CHECK(says("[...document.querySelector('#config-counter').shadowRoot.querySelectorAll('input')].map(i => i.dataset.key + '=' + i.type + ' ' + i.value).join()", "step=text 1,down=checkbox off"));
    const auto save = [&](const char* step, const char* down) {
        js(QString("((s, d) => { s.value = '%1'; s.dispatchEvent(new Event('input')); if (d.checked !== ('%2' === 'on')) d.click() })(%3, %4), 1").arg(step, down, set.arg("[data-key=step]"), set.arg("[data-key=down]")));
        js("(" + set.arg("button") + ".click(), 1)");
    };
    const auto kept = [&] { return js("(globalThis.has = null, ivx.call('settings_of', {name: 'counter'}).then(r => has = r.settings.step.value + ' ' + r.settings.down.value), 1)"), rig.wait([&] { return js("has") != "null"; }), js("has"); };
    save("5", "on");
    CHECK(rig.wait([&] { return kept() == "5 true"; }) && says(set.arg("[data-key=down]") + ".checked", "true"));
    save("many", "on");
    CHECK(says(set.arg(".msg") + ".textContent.startsWith('Count by: ')", "true") && rig.wait([&] { return kept() == "5 true"; }) && js(set.arg("[data-key=step]") + ".value") == "many");
    save("5000", "on");
    CHECK(says(set.arg(".msg") + ".textContent", "Count by: not taken") && rig.wait([&] { return kept() == "5 true"; }));
    save("", "off");
    CHECK(rig.wait([&] { return kept() == "1 false"; }));
    // Set by another than this page, it is in the card soon: IVI Core says that a plugin changed.
    rig.wait([] { return false; }, 2500);
    js("(ivx.call('settings_of', {name: 'counter', set: {step: 7}}), 1)");
    CHECK(rig.wait([&] { return js(set.arg("[data-key=step]") + ".value") == "7"; }, 8000));
    js("(ivx.call('settings_of', {name: 'settings'}).then(() => has = 'came', () => has = 'none'), 1)");
    CHECK(says("has", "none"));
    std::puts("PASS NS-08 what a person can set of a car's plugin is in Live's own card for it: kept by the plugin, a wrong one refused with a word");

    // The marketplace: the same rows, with Live's own buttons.
    const auto offer = [](const char* name, const char* version) { return QJsonObject{{"name", name}, {"category", "services/information"}, {"about", "What it is"}, {"version", version}}; };
    shop.tell({{"there", true}, {"valid", true}, {"plugins", QJsonArray{offer("tides", "1.2.0"), offer("counter", "0.10.0"), offer("settings", "0.2.0"), offer("elsewhere", "")}}});
    const auto msg = QString("plugs.querySelector('.msg').textContent");
    const auto press_ = [&](const char* name, const char* button) {
        js(QString("([...row('%1').querySelectorAll('button')].find(b => b.textContent === '%2').click(), 1)").arg(name, button));
    };
    const auto check = [&] { js("(plugs.querySelector('.refresh').click(), 1)"); };
    // Not known to the page yet: it asks now and then. A page that begins asks at once.
    js("(location.reload(), 1)");
    const QString again = "(globalThis.plugs = document.querySelector('nina-plugins-card')?.shadowRoot, globalThis.row = name => [...plugs.querySelectorAll('.pl')].find(r => r.querySelector('b').textContent === name),"
       " globalThis.told = name => (r => r && [...r.querySelectorAll('.pill, .what > div, button, .plugsw')].map(e => e.textContent || 'switch').join('|'))(row(name)), !!plugs)";
    CHECK(rig.wait([&] { return js(again) == "true" && js("told('tides')") != "undefined"; }, 15000));
    CHECK(js("told('tides')") == "plugin|What it is \u00b7 1.2.0 \u00b7 from ivx|Install" && js("told('elsewhere')") == "undefined");
    CHECK(js("told('counter')").contains("|counter@ivx \u00b7 0.1.0|") && js("told('counter')").endsWith("Configure|Upgrade to 0.10.0|Test|Uninstall"));  // it runs well: no Restart
    CHECK(js("told('settings')").endsWith("ships with her (0.1.2)|Upgrade to 0.2.0") && !js("told('settings')").contains("Uninstall") && js("told('recipes').startsWith('installed|')") == "true");
    CHECK(js("plugs.querySelector('.mks .mk b').textContent") == "ivx");
    // A closed branch counts what the car has, its own among them, and not what is only offered.
    CHECK(js("[...plugs.querySelectorAll('.br')].every(b => { const has = [...b.querySelectorAll('.pl')], offered = has.filter(r => [...r.querySelectorAll('button')].some(x => x.textContent === 'Install'));"
             " return b.querySelector('.tally').textContent.startsWith(`${has.length - offered.length} of ${has.length} in use`) })") == "true");
    js("(plugs.querySelectorAll('.br > summary').forEach(s => s.click()), 1)");
    rig.wait([] { return false; }, 300);
    CHECK(core.ask("grab settings nina-market") == "ok");
    std::puts("PASS NS-14 with a marketplace: Install, Upgrade and Uninstall are Live's own; a plugin that runs well has no Restart; what belongs to the car has no Uninstall, what does not fit is not there");

    shop.refuse = {{"done", false}, {"said", "only while the car is parked"}};
    press_("tides", "Install");
    CHECK(says(msg, "only while the car is parked") && shop.all() == "install tides");
    press_("tides", "Install");
    CHECK(says(msg, "installing tides\u2026") && rig.wait([&] { return shop.all() == "install tides|install tides"; }));
    rig.wait([] { return false; }, 2500);
    CHECK(js(msg) == "installing tides\u2026");
    shop.did(false, "refused: rights on the vehicle that are not its own");
    CHECK(says(msg, "refused: rights on the vehicle that are not its own"));
    rig.wait([] { return false; }, 6500);  // Live takes a good word away after five seconds; a refusal stays
    CHECK(js(msg) == "refused: rights on the vehicle that are not its own");
    press_("counter", "Upgrade to 0.10.0");
    CHECK(says(msg, "upgrading counter\u2026") && rig.wait([&] { return shop.all().endsWith("|install counter"); }));
    shop.did(true, "counter 0.10.0 installed");
    CHECK(says(msg, "counter 0.10.0 installed"));
    press_("counter", "Uninstall");
    CHECK(rig.wait([&] { return shop.all().endsWith("|remove counter"); }));
    shop.did(true, "counter removed");
    CHECK(says(msg, "counter removed"));
    // The listing has something else now, and is out of date the next time.
    check();
    CHECK(says(msg, "checking the marketplaces\u2026") && rig.wait([&] { return shop.all().endsWith("|refresh "); }));
    shop.tell({{"plugins", QJsonArray{offer("news", "1.0.0"), offer("counter", "0.0.9")}}});
    shop.did(true, "the marketplace is up to date");
    CHECK(says("told('news')", "plugin|What it is \u00b7 1.0.0 \u00b7 from ivx|Install") && js("told('tides')") == "undefined" && !js("told('counter')").contains("Upgrade"));
    check();
    CHECK(rig.wait([&] { return shop.all().endsWith("|refresh |refresh "); }));
    shop.tell({{"valid", false}});
    shop.did(true, "the marketplace's listing is out of date");
    CHECK(says("told('news')", "undefined") && js("told('counter')").endsWith("|Uninstall"));
    std::puts("PASS NS-15 what a person presses is asked with the plugin's name alone; the card waits, and says what came of it in the installer's words");

    js("(row('counter').querySelector('.plugsw').click(), 1)");
    CHECK(says(msg, "not in the car yet") && says("row('counter').querySelector('.plugsw').checked", "true"));
    press_("counter", "Test");
    CHECK(says(msg, "counter is ready"));
    const auto old = rig.life(rig.plugin("counter"));
    js("(plugs.host.act('plugin_restart', 'counter', ''), 1)");
    CHECK(rig.anew(rig.plugin("counter"), old));
    js("(plugs.querySelector('.from').value = 'someone/else', plugs.querySelector('.addmk').click(), 1)");
    CHECK(says(msg, "not in the car: it has its own") && shop.all().endsWith("|refresh |refresh "));
    std::puts("PASS NS-16 the switch goes back and says that it is not in the car; Test and Restart are the car's; no other marketplace is added");

    // The development door (market/README.md): a second marketplace by Live's own Add, where the car's marketplace has the door.
    const auto add = [&](const QString& from) { js(QString("(plugs.querySelector('.from').value = '%1', plugs.querySelector('.addmk').click(), 1)").arg(from)); };
    const QString marketplaces = "[...plugs.querySelectorAll('.mks .mk')].map(r => r.querySelector('b').textContent + (r.querySelector('button') ? '+Remove' : '')).join('|')";
    const auto had = shop.all();
    add("https://lab.example/market");  // without the door: as before, and nothing is asked
    rig.wait([] { return false; }, 1500);
    CHECK(js(msg) == "not in the car: it has its own" && shop.all() == had && js(marketplaces) == "ivx");
    shop.tell({{"source", QJsonObject{{"server", ""}, {"number", 0}, {"valid", false}}}});
    js("(location.reload(), 1)");
    CHECK(rig.wait([&] { return js(again) == "true" && js("told('counter')") != "undefined"; }, 15000));
    CHECK(js(marketplaces) == "ivx");
    add("someone/else");  // what is no http(s) address stays Live's
    CHECK(says(msg, "not in the car: it has its own") && shop.all() == had);
    shop.refuse = {{"done", false}, {"said", "a second marketplace's address is https://, or http:// to an address of a private network"}};
    add("http://203.0.113.7/market");
    CHECK(says(msg, "a second marketplace's address is https://, or http:// to an address of a private network") && shop.all() == had + "|source http://203.0.113.7/market");
    CHECK(js(marketplaces) == "ivx");
    shop.refuse = {{"done", true}, {"said", "the second marketplace is https://lab.example/market: it is asked at the next refresh"}};
    add(" https://lab.example/market ");
    CHECK(rig.wait([&] { return shop.all().endsWith("|source https://lab.example/market"); }) && says(marketplaces, "ivx|https://lab.example/market+Remove"));
    CHECK(says(msg, "the second marketplace is https://lab.example/market: it is asked at the next refresh"));
    CHECK(js("[...plugs.querySelectorAll('.mks .mk')][1].textContent.includes('a second marketplace, for testing')") == "true");
    shop.refuse = {{"done", true}, {"said", "the second marketplace is gone"}};
    js("([...plugs.querySelectorAll('.mks .mk')][1].querySelector('button').click(), 1)");
    CHECK(rig.wait([&] { return shop.all().endsWith("|source https://lab.example/market|source "); }) && says(marketplaces, "ivx"));
    std::puts("PASS NS-27 the development door: an http(s) address in Live's Add sets a second marketplace, which stands beside ivx with Remove; refused, it says why; "
              "without the door, or what is no address, as before");
    js("(globalThis.page = document.querySelector('section.page.on'), 1)");

    // So does the right dial.
    js("(page.scrollTop = 0, ivx.turned({dial: 'in', by: 1}), 1)");
    CHECK(says("Math.round(page.scrollTop)", "96"));
    js("(ivx.turned({dial: 'right', by: -1}), 1)");
    CHECK(says("Math.round(page.scrollTop)", "0"));
    js("(ivx.pointed({name: 'counter'}), 1)");
    CHECK(says("document.querySelector('#config-counter').classList.contains('configure') && page.scrollTop > 1000", "true"));
    js("(document.querySelector('nina-bubble-card').shadowRoot.querySelector('.plan').scrollIntoView({block: 'center'}), 1)");
    CHECK(core.ask("grab settings nina-bubble") == "ok");
    std::puts("PASS NS-09 the right dial scrolls Live's page, a finger too, and Configure elsewhere leads to the plugin's card");

    js("(globalThis.quiet = 0, __ninaTransport.stream().addEventListener('ev', m => quiet += JSON.parse(m.data).ev === 'settings'), 1)");
    js("(" + part(".dndw", "click()") + ", 1)");
    CHECK(says("quiet > 0", "true"));  // it is told, before the next is listened for
    js("(globalThis.heard = [], __ninaTransport.stream().addEventListener('ev', m => heard.push(JSON.parse(m.data))), 1)");
    js("(" + part(".greetw", "click()") + ", 1)");
    CHECK(says("heard.length", "1") && says("heard[0].greet + ' ' + heard[0].dnd.on + ' ' + heard[0].wrong", "true true undefined"));
    CHECK(says(part(".dndw", "checked"), "true") && js(part(".greetmsg", "textContent")) == "");
    std::puts("PASS NS-02 what the person changes reaches her node, and what her panel tells reaches the page; another card's does not");

    const auto ask = [&](const char* name, const QString& path, const QString& body) {
        js(QString("(globalThis.%1 = undefined, __ninaTransport.call('', '%2', %3).then(r => %1 = r, e => %1 = {gone: e.message}), 1)").arg(name, path, body));
    };
    ask("long", "/api/do", "{action: 'test_long'}");
    CHECK(says("globalThis.long?.long?.length", "39980") && says("heard.at(-1).long?.length", "39970"));
    ask("over", "/api/do", "{action: 'x'.repeat(4000)}");
    CHECK(says("globalThis.over?.error", "too long for the car"));
    ask("none", "/api/guest", "{}");
    CHECK(says("globalThis.none?.error", "not in a car"));
    std::puts("PASS NS-03 an answer of 40 KB arrives whole, and so does an event; what cannot be asked is said to the page, not lost");

    // An event is missed: every card is told again what is so.
    CHECK(says(part(".greetw", "checked"), "true"));
    js("(" + part(".greetw", "checked = false") + ", 1)");
    ask("missed", "/api/do", "{action: 'test_miss'}");
    CHECK(says(part(".greetw", "checked"), "true") && says(part(".dndw", "checked"), "true"));
    std::puts("PASS NS-04 an event is missed: all is told again");

    CHECK(rig.kill(mine) && says(part(".dndw", "checked"), "false") && says("ivx.available", "true"));
    js("(" + part(".greetw", "click()") + ", 1)");
    CHECK(says("heard.at(-1).greet", "true"));
    std::puts("PASS NS-05 her process is killed: the page has the new one's state, and hears it");

    // Live's lists are chosen from in the page: the engine's own is not in the window's picture.
    const QString voice = "document.querySelector('nina-persona-card').shadowRoot.querySelector('.pvoice')", list = "document.querySelector('ivx-choice')";
    // Her new process may still tell what it has: then once more.
    CHECK(rig.wait([&] {
        js("(__ninaTransport.stream().dispatchEvent(new MessageEvent('ev', {data: JSON.stringify({ev: 'personas', active: 'nina', voices: [...Array(12)].map((_, i) => 'Voice ' + i), list: [{name: 'nina', said: 'Nina', voice: 'Aoede', moods: []}]})})), 1)");
        rig.wait([] { return false; }, 1000);
        return js(voice + ".options.length") == "13";
    }, 15000));
    js("(" + voice + ".scrollIntoView({block: 'center'}), 1)");
    rig.wait([] { return false; }, 500);
    const auto press = [&](const QString& of) { return core.ask("touch settings " + js("(r => [r.x + r.width / 2, r.y + r.height / 2].join(' '))(" + of + ".getBoundingClientRect())")) == "ok"; };
    js("(globalThis.taken = '', " + voice + ".addEventListener('change', e => taken = e.target.value, {once: true}), 1)");
    CHECK(press(voice) && says(list + " !== null", "true"));
    CHECK(js("(r => r.top >= 0 && r.bottom <= innerHeight)(" + list + ".shadowRoot.querySelector('div').getBoundingClientRect())") == "true");
    js("(" + list + ".shadowRoot.querySelector('div').scrollTop = 9999, 1)");
    CHECK(press(list + ".shadowRoot.querySelector('button:last-child')") && says("taken", "Voice 11"));
    std::puts("PASS NS-12 a long list stands on the screen, and its last choice is taken");

    js("(document.querySelector('nina-bubble-card').shadowRoot.querySelector('.plan').scrollIntoView({block: 'center'}), 1)");
    const QString plan = "document.querySelector('nina-bubble-card').shadowRoot.querySelector('.plan')";
    // On the screen and touched by nobody it needs no more memory, and asks for the plugins only when one of them changed.
    // in kB: whole MiB on each side made a growth of 2 to 2.3 MiB fail or pass by where the MiB fell (main 0 of 9, its veil's
    // change 3 of 10); the bound is the same 3 MiB
    const auto uses = [&] { return Rig::run("/bin/sh", {"-c", "grep RssAnon /proc/" + Rig::renderers().value(0) + "/status | tr -dc 0-9"}).second.toInt(); };
    // How far out the waves are, along the axis to the right of her, in pixels of the canvas: the places where something is drawn.
    const QString out = "((c, e) => { const s = c.width / 5, y = Math.round(e.getAttribute('cy') * s), row = c.getContext('2d').getImageData(0, y, c.width, 1).data, at = [];"
                        " for (let x = Math.ceil(e.getAttribute('cx') * s); x < c.width; x++) if (row[4 * x + 3] && !row[4 * x - 1]) at.push(x); return at.join() })(" + plan + ".querySelector('canvas'), " + plan + ".querySelector('.edge'))";
    js("(globalThis.asked = 0, (own => ivx.call = (what, given) => (asked += what === 'plugins', own.call(ivx, what, given)))(ivx.call), 1)");
    const int before = uses();
    const auto then = js(out);
    rig.wait([] { return false; }, 10000);
    const auto now = js(out);
    qInfo() << "kB in ten seconds:" << before << "->" << uses() << "waves at:" << then << now << "asked:" << js("asked");
    CHECK(uses() < before + 3 * 1024 && rig.wait([&] { return js(out) != now; }, 1000) && now.split(',').size() >= 2 && js("asked").toInt() <= 1);
    CHECK(js(plan + ".querySelectorAll('animate').length") == "0");
    // The engine's full collection (WebPages.cpp, bugs.md #16) is no page's: not on the window of ours, nor of a frame made
    // empty by it, nor of a frame of another origin (sandboxed: it says itself what it has; a frame from the network is refused
    // here, by the engine's proxy)
    CHECK(js("typeof __ivxCollect + ' ' + typeof gc") == "undefined undefined");
    js("(globalThis.foreign = '', addEventListener('message', e => e.data?.held !== undefined && (foreign = e.data.held)), 1)");
    js("(f => { f.id = 'empty'; document.body.append(f); const g = document.createElement('iframe'); g.sandbox = 'allow-scripts'; g.srcdoc = '<script>parent.postMessage({held: typeof __ivxCollect + \\' \\' + typeof gc}, \\'*\\')</script>'; g.id = 'foreign'; document.body.append(g); return 1 })(document.createElement('iframe'))");
    CHECK(says("foreign", "undefined undefined"));
    const auto blank = js("typeof document.getElementById('empty').contentWindow.__ivxCollect");
    qInfo() << "a frame made empty by the page has the collection:" << blank;  // the remainder revisor accepted, if it is there
    js("(document.getElementById('empty').remove(), document.getElementById('foreign').remove(), 1)");
    // Left alone, its memory levels off within a minute: a full collection once it has asked or drawn, every 30 s. Without
    // it the same minute grew by 1.1 MiB (29 December 2026), and on until its process was ended
    // and what Live's cards read on a clock is asked of her once (nina.js): the bubble card's /api/recent every 5 s, the
    // activity's every 15 s (car.js). Her node here refuses it, as a car's does: asked again once her link came again
    js("(globalThis.recent = 0, (own => ivx.call = (what, given) => (recent += what === 'page' && given?.path === '/api/recent', own.call(ivx, what, given)))(ivx.call), 1)");
    rig.wait([] { return false; }, 35000);
    const int levelled = uses();
    CHECK(js("recent").toInt() <= 1);
    js("(ivx.dispatchEvent(new CustomEvent('heard', {detail: {name: 'ev', data: JSON.stringify({ev: 'presence'})}})), 1)");
    rig.wait([] { return false; }, 6000);
    CHECK(js("recent").toInt() <= 1);  // one of her events: a refusal stands
    js("(['down', 'up'].forEach(name => ivx.dispatchEvent(new CustomEvent('heard', {detail: {name, data: ''}}))), recent = 0, 1)");
    rig.wait([] { return false; }, 60000);
    qInfo() << "/api/recent asked after her link came again:" << js("recent");
    CHECK(js("recent").toInt() >= 1 && js("recent").toInt() <= 2);
    qInfo() << "kB a minute after a collection:" << levelled << "->" << uses();
    CHECK(uses() < levelled + 600);
    // The canvas lies on the drawing, and the waves end at the bubble's edge.
    CHECK(js("((a, b) => Math.abs(a.left - b.left) < 6 && Math.abs(a.top - b.top) < 6 && Math.abs(a.right - b.right) < 6 && Math.abs(a.bottom - b.bottom) < 6)(" + plan + ".querySelector('canvas').getBoundingClientRect(), " + plan + ".querySelector('.wall').getBoundingClientRect())") == "true");
    // A finger beside the edge scrolls the page, on it it moves the edge and not the page.
    const QString at = "(m => { const e = " + plan + ".querySelector('.edge'), q = " + plan + ".createSVGPoint(); q.x = +e.getAttribute('cx') + +e.getAttribute('r') + m; q.y = +e.getAttribute('cy');"
                       " const s = q.matrixTransform(" + plan + ".getScreenCTM()); return s.x + ' ' + s.y })", edge = plan + ".querySelector('.edge').getAttribute('r')", top = "Math.round(page.scrollTop)";
    auto was = std::pair(js(edge), js(top).toInt());
    CHECK(core.ask("drag settings page 0 -90 " + js(at + "(.5)")) == "ok");
    CHECK(rig.wait([&] { return js(top).toInt() > was.second + 40; }, 3000) && js(edge) == was.first);
    js("(" + plan + ".scrollIntoView({block: 'center'}), 1)");
    rig.wait([] { return false; }, 500);
    was.second = js(top).toInt();
    // Let go, the edge is where her panel says; this stand-in does not keep it.
    js("(globalThis.moved = [], new MutationObserver(() => moved.push(+" + edge + ")).observe(" + plan + ".querySelector('.edge'), {attributes: true}), 1)");
    CHECK(core.ask("drag settings page 60 -30 " + js(at + "(0)")) == "ok" && js("Math.max(...moved) > " + was.first + " + .2") == "true" && js(top).toInt() == was.second);
    js("(" + plan + ".querySelector('.edge').setAttribute('r', .5), 1)");
    CHECK(rig.wait([&] { return js("(at => at && Math.max(...at.split(',')) / (" + plan + ".querySelector('canvas').width / 5) < .8)(" + out + ")") == "true"; }, 3000));
    CHECK(core.ask("grab settings nina-waves") == "ok");
    std::puts("PASS NS-13 the settings stand on the screen: the waves about her move, the memory stays, and a finger moves the bubble by its edge only");

    // Half the size (the owner, 28 December 2026: "you can scale down all settings. In the half"; the bubble "quite big. It's not
    // possible to see it at all"). What it was is measured on the same page at once: its zoom and the bubble's limit taken off.
    // Each card within the screen's width; the bubble half of what it was at most, whole on the page, its edge in sight and in hand.
    js("(globalThis.sizes = () => { const r = e => e.getBoundingClientRect(), b = document.querySelector('nina-bubble-card').shadowRoot;"
       " const p = r(b.querySelector('.plan')), i = r(document.querySelector('nina-settings-card').shadowRoot.querySelector('.icon'));"
       " return [p.width, p.height, i.width].map(v => Math.round(v * 10) / 10) },"
       " globalThis.was = () => { const at = document.querySelector('section.page.on'), p = document.querySelector('nina-bubble-card').shadowRoot.querySelector('.plan');"
       " at.style.zoom = 1; p.style.maxWidth = 'none'; const s = sizes(); at.style.zoom = p.style.maxWidth = ''; return s },"
       " globalThis.within = () => [...document.querySelector('section.page.on').children].filter(c => c.checkVisibility())"
       " .filter(c => (r => !(r.left >= 0 && r.right <= innerWidth + .5 && r.width > 0))(c.getBoundingClientRect())).map(c => c.localName).join() || 'all', 1)");
    // in sight: the drawing within the page's box, and the point a finger takes the edge by within the drawing; the drawing's
    // own picture of the screen (getScreenCTM, by which the card reads a finger) where the engine draws it
    const QString sight = "((p, w, page) => { const r = p.getBoundingClientRect(), s = page.getBoundingClientRect(), [x, y] = " + at + "(0).split(' ').map(Number),"
                          " m = p.getScreenCTM(), b = w.getBBox(), q = p.createSVGPoint(), c = w.getBoundingClientRect(), o = [[b.x, b.y], [b.x + b.width, b.y + b.height]].map(([u, v]) => (q.x = u, q.y = v, q.matrixTransform(m)));"
                          " return [r.left >= 0 && r.right <= innerWidth + .5, r.top >= s.top - .5 && r.bottom <= s.bottom + .5, x > r.left && x < r.right && y > r.top && y < r.bottom,"
                          " Math.abs(o[0].x - c.left) < 3 && Math.abs(o[0].y - c.top) < 3 && Math.abs(o[1].x - c.right) < 3 && Math.abs(o[1].y - c.bottom) < 3].map(Number).join('') })"
                          "(" + plan + ", " + plan + ".querySelector('.wall'), document.querySelector('section.page.on'))";
    const auto halved = [&](const char* screen) {
        js("(" + plan + ".scrollIntoView({block: 'center'}), 1)");
        rig.wait([] { return false; }, 800);
        const auto then = js("was().join(' ')").split(' '), now = js("sizes().join(' ')").split(' ');
        qInfo() << screen << "the bubble's drawing and a card's icon, px (width height icon) before:" << then << "now:" << now << "cards outside the screen's width:" << js("within()") << "in sight:" << js(sight);
        return then.size() == 3 && now.size() == 3 && now[0].toDouble() <= then[0].toDouble() / 2 + .5 && now[1].toDouble() <= then[1].toDouble() / 2 + .5
            && std::abs(now[2].toDouble() - then[2].toDouble() / 2) < .5 && js("within()") == "all" && js(sight) == "1111";
    };
    CHECK(halved("1280x340"));
    // A finger on the edge sets the bubble anew: what is sent to her panel is larger, so is her gain.
    js("(document.querySelector('nina-bubble-card').load(), globalThis.gains = [], globalThis.gainsWas = __ninaTransport.call,"
       " __ninaTransport.call = (at, path, body, ...more) => (path === '/api/prefs' && 'bubble' in (body || {}) && gains.push(body.bubble), gainsWas(at, path, body, ...more)), 1)");
    rig.wait([] { return false; }, 800);
    const double r0 = js(edge).toDouble();
    const auto said = js("document.querySelector('nina-bubble-card').shadowRoot.querySelector('.r').textContent");
    CHECK(core.ask("drag settings page 40 0 " + js(at + "(0)")) == "ok" && rig.wait([&] { return js("gains.length") == "1"; }, 3000));
    qInfo() << "the bubble before:" << r0 << said << "sent:" << js("gains[0]");
    CHECK(js("gains[0]").toDouble() > r0 + .2);
    js("(__ninaTransport.call = gainsWas, 1)");
    CHECK(core.ask("grab settings nina-half") == "ok");
    CHECK(core.ask("size settings 450 800") == "ok" && says("innerWidth + ' ' + innerHeight", "450 800") && halved("450x800"));
    CHECK(core.ask("grab settings nina-half-upright") == "ok");
    CHECK(core.ask("size settings 1280 340") == "ok" && says("innerWidth + ' ' + innerHeight", "1280 340"));
    std::puts("PASS NS-28 the page at half its size: each card within the screen's width, the bubble half of what it was or less and whole on the page, "
              "its edge in sight and in a finger's hold, and a drag of it sets her gain");

    // The car's own card, last after Live's: its software as UCM says it, asked of Nina (/api/software, IVX-PLT-UPD v0.1 §6).
    // Her stand-in answers as she does from UCM, and the test moves UCM (test_software). What the card says: its line, its
    // button (off: pressed in vain), the parked note, the answer to a press.
    const QString soft = "(globalThis.sw = () => document.querySelector('ivx-software-card')?.shadowRoot,"
        " globalThis.swsaid = () => (r => r && [r.querySelector('.line').textContent, r.querySelector('.go').hidden ? '-' : r.querySelector('.go').textContent + (r.querySelector('.go').disabled ? ' off' : ''),"
        "   r.querySelector('.park').hidden ? '' : r.querySelector('.park').textContent, r.querySelector('.msg').textContent].join('|'))(sw()),"
        " globalThis.ucm = more => __ninaTransport.call('', '/api/do', {action: 'test_software', ...more}), globalThis.reread = () => document.dispatchEvent(new Event('visibilitychange')),"
        " globalThis.reads = 0, globalThis.swWas = __ninaTransport.call,"
        " __ninaTransport.call = (at, path, body, ...more) => (path === '/api/software' && body?.do === 'state' && ++reads, swWas(at, path, body, ...more)), 1)";
    const auto tap = [&] { js("(sw().querySelector('.go').click(), 1)"); };
    const auto still = [&] {  // no more reads: none for three seconds
        const auto n = js("reads");
        rig.wait([] { return false; }, 3000);
        return js("reads") == n;
    };
    const auto grab = [&](const char* name) {  // the card in sight, then its picture
        js("(document.querySelector('ivx-software-card').scrollIntoView({block: 'start'}), 1)");
        rig.wait([] { return false; }, 1000);
        return core.ask(QString("grab settings ") + name) == "ok";
    };
    js(soft);
    CHECK(says("[...document.querySelector('section.page[data-path=settings]').children].at(-1).localName", "ivx-software-card"));
    CHECK(says("swsaid().startsWith('Software ivx-1.4.0 \u00b7 up to date, checked ') && swsaid().endsWith('|Check for update||')", "true"));
    CHECK(says("document.querySelector('ivx-software-card').checkVisibility()", "true") && still() && grab("ivx-software"));
    std::puts("PASS NS-17 the car's software card, after Live's: up to date, as UCM says it, with Check for update; nothing asked again");

    tap();
    CHECK(says("swsaid()", "Asking for an update\u2026|Check for update off||"));
    const auto first = js("reads").toInt();
    js("ucm({step: 'offered', offered: 'ivx-1.5.0'})");
    CHECK(says("swsaid()", "ivx-1.5.0 is ready to install|Update||") && js("reads").toInt() > first);
    tap();
    CHECK(says("swsaid()", "Downloading ivx-1.5.0\u2026|Update off||"));
    js("ucm({step: 'installing', reason: 'waiting for the call to end'})");
    CHECK(says("swsaid()", "Waits for the call to end|Update off||"));
    js("ucm({reason: 'waiting for the car to be parked'})");
    CHECK(says("swsaid()", "Waits for the car to be parked|Update off||"));
    js("ucm({reason: ''})");
    CHECK(says("swsaid()", "Installing ivx-1.5.0. Do not switch the car off.|Update off||"));
    js("ucm({step: 'done', runs: 'ivx-1.5.0', offered: ''})");
    CHECK(says("swsaid()", "Updated to ivx-1.5.0|Check for update||") && still());
    std::puts("PASS NS-18 Check, then Update of what is offered: while a step is under way the button is off and the card asks every 2 s, then no more; while the car waits before it lays, it says for what");

    js("ucm({step: 'offered', offered: 'ivx-1.6.0', parked: 'false'})");
    js("reread()");
    CHECK(says("swsaid()", "ivx-1.6.0 is ready to install|Update off|Park the car to update|") && grab("ivx-software-park"));
    tap();
    rig.wait([] { return false; }, 1000);
    js("(swWas('', '/api/software', {do: 'state'}).then(s => globalThis.now = s.step), 1)");
    CHECK(says("now", "offered") && js("swsaid()") == "ivx-1.6.0 is ready to install|Update off|Park the car to update|");
    js("ucm({parked: '', refuse: 'the car is not parked'})");
    js("reread()");
    CHECK(says("swsaid()", "ivx-1.6.0 is ready to install|Update||"));
    tap();
    CHECK(says("swsaid()", "ivx-1.6.0 is ready to install|Update||the car is not parked"));
    std::puts("PASS NS-19 not parked by her word: Update is off and says why; no word: UCM refuses, and its reason is shown as it is");

    js("ucm({refuse: '', parked: 'true', step: 'installing'})");
    js("(location.reload(), 1)");
    rig.wait([] { return false; }, 1500);
    CHECK(says("document.querySelector('ivx-software-card')?.shadowRoot.querySelector('.line').textContent", "Installing ivx-1.6.0. Do not switch the car off."));
    js(soft);
    CHECK(says("swsaid()", "Installing ivx-1.6.0. Do not switch the car off.|Update off||"));
    js("ucm({step: 'failed', runs: 'ivx-1.5.0', reason: 'the bundle did not verify'})");
    CHECK(says("swsaid()", "The update did not go in: the bundle did not verify. The car runs ivx-1.5.0.|Check for update||") && still());
    std::puts("PASS NS-20 the page is loaded again in the middle of an install: the card reads the state anew and follows it to its end");

    js("ucm({silent: true})");
    js("reread()");
    CHECK(says("swsaid()", "The update service does not answer.|-||"));
    js("ucm({step: 'no_server', reason: 'no route to the server'})");
    js("reread()");
    CHECK(says("swsaid()", "The update server cannot be reached: no route to the server|Check for update||"));
    std::puts("PASS NS-21 UCM silent: the card says so; the server unreachable: UCM's words");

    js("ucm({step: 'unknown', runs: 'ivx-1.5.0', reason: ''})");
    js("reread()");
    CHECK(says("swsaid().startsWith('Software ivx-1.5.0, checked ') && swsaid().endsWith('|Check for update||') && !swsaid().includes('up to date')", "true"));
    std::puts("PASS NS-22 the step not known: the software that runs and when it was checked, and nothing said of being up to date");

    js("ucm({valid: 'false', reason: 'this car is updated at its workshop'})");
    js("reread()");
    CHECK(says("swsaid()", "this car is updated at its workshop|-||"));
    js("ucm({valid: 'true', step: 'up_to_date'})");
    js("reread()");
    CHECK(says("swsaid().startsWith('Software ivx-1.5.0 \u00b7 up to date, checked ') && swsaid().endsWith('|Check for update||')", "true"));
    std::puts("PASS NS-23 a car with no update a person starts (valid false): UCM's reason and no button; valid again, the card as before");

    // Settings › Appearance, the car's own card (car.js): Auto, Light or Dark. It sends, Nina keeps it (her stand-in here) and tells the
    // System UI; the card lights her word, and what the screen shows now is the page's ivx.mode.
    const QString look = "(globalThis.lk = () => (r => r && [[...r.querySelectorAll('.modes button')].map(b => b.textContent + (b.getAttribute('aria-pressed') === 'true' ? '*' : '')).join(','),"
                         " ...['.line', '.now', '.msg'].map(p => r.querySelector(p).textContent)].join('|'))(document.querySelector('ivx-appearance-card')?.shadowRoot),"
                         " globalThis.choose = key => document.querySelector('ivx-appearance-card').shadowRoot.querySelector('.modes .' + key).click(), 1)";
    const auto choose = [&](const char* key) { js(QString("(choose('%1'), 1)").arg(key)); };
    js(look);
    CHECK(says("lk()", "Auto*,Light,Dark|Auto follows the sun where the car is: light from sunrise to sunset, dark at night.|Now: dark|"));
    choose("light");
    CHECK(says("lk()", "Auto,Light*,Dark|Fixed: stays light until you choose Auto again.|Now: dark|"));     // what is shown is the System UI's to say
    js("(globalThis.kept = '', __ninaTransport.call('', '/api/appearance', {do: 'state'}).then(s => kept = s.choice), 1)");
    CHECK(says("kept", "light") && core.ask("mode day") == "ok" && says("lk()", "Auto,Light*,Dark|Fixed: stays light until you choose Auto again.|Now: light|"));
    js("(document.querySelector('ivx-appearance-card').scrollIntoView({block: 'start'}), 1)");
    rig.wait([] { return false; }, 1000);
    CHECK(core.ask("grab settings ivx-appearance-day") == "ok");
    js("(location.reload(), 1)");
    rig.wait([] { return false; }, 1500);
    CHECK(rig.wait([&] { return js(look) == "1" && js("lk()") == "Auto,Light*,Dark|Fixed: stays light until you choose Auto again.|Now: light|"; }, 15000));
    choose("dark");
    CHECK(says("lk()", "Auto,Light,Dark*|Fixed: stays dark until you choose Auto again.|Now: light|") && core.ask("mode night") == "ok" && says("lk()", "Auto,Light,Dark*|Fixed: stays dark until you choose Auto again.|Now: dark|"));
    js("(document.querySelector('ivx-appearance-card').scrollIntoView({block: 'start'}), 1)");
    rig.wait([] { return false; }, 1000);
    CHECK(core.ask("grab settings ivx-appearance-night") == "ok");
    choose("auto");
    CHECK(says("lk()", "Auto*,Light,Dark|Auto follows the sun where the car is: light from sunrise to sunset, dark at night.|Now: dark|"));
    std::puts("PASS NS-25 Settings › Appearance: Auto, Light and Dark are sent to Nina and her word is lit; it is hers after the page begins again; the screen's mode is the page's");
    js("(__ninaTransport.call('', '/api/do', {action: 'test_appearance', missing: true}), 1)");
    rig.wait([] { return false; }, 500);
    choose("light");
    CHECK(says("lk()", "Auto*,Light,Dark|Auto follows the sun where the car is: light from sunrise to sunset, dark at night.|Now: dark|Not in a car."));
    std::puts("PASS NS-26 a Nina that has no Appearance: the card says what she answers, and lights nothing that she did not keep");

    // plugins/common/CarPluginsCard.h, plugin_switch: what the page asks reaches ivx-plugind, and what is off is told so.
    const auto page = [&](const QString& what) { return rig.core->ask("page settings " + what); };  // the IVI Core of now: it is started again below
    const auto call = [&](const char* what, const char* with, const char* take) {
        page(QString("(globalThis.got = '', globalThis.ivx.call('%1', %2).then(a => got = String((a => %3)(a)), () => got = 'nobody'), 1)").arg(what, with, take));
        return rig.wait([&] { return !page("got").isEmpty(); }, 5000) ? page("got") : QString("slow");
    };
    const char* off = "(p => p.off + ' ' + p.state)(a.plugins.find(p => p.name === 'counter'))";
    CHECK(call("plugins", "{}", off).startsWith("false "));
    const auto asked = shop.all();
    CHECK(call("plugin_switch", "{name: 'counter', on: false}", "a.done") == "true" && shop.all() == asked + "|off counter");
    shop.did(true, "counter is switched off");
    CHECK(call("market", "{}", "[a.last.what, a.last.name, a.last.done, a.last.said].join()") == "off,counter,true,counter is switched off");
    shop.refuse = {{"done", false}, {"said", "another change of the plugins is at work"}};
    CHECK(call("plugin_switch", "{name: 'counter', on: true}", "a.done + ' ' + a.said") == "false another change of the plugins is at work" && shop.all() == asked + "|off counter|on counter");
    CHECK(call("plugin_switch", "{name: 'counter'}", "a.done + ' ' + a.said") == "false on or off?" && shop.all() == asked + "|off counter|on counter");
    CHECK(write(rig.root + "/switched-off", "counter\n") && rig.startCore() && rig.show(mine, "settings"));
    CHECK(rig.wait([&] { return call("plugins", "{}", off) == "true off"; }, 15000));
    std::puts("PASS NS-28 plugin_switch {name, on} is asked of the installer and its refusal told; one that is off has `off`");
    CHECK(rig.supervisor->end());
    return 0;
}
