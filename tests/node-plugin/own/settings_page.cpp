// The car's settings page (plugins/settings/web/settings.html) over a node that stands in for Nina's. All else is real:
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
    std::atomic<bool> quick = true;  // a refresh is over at once, and is not in `asked`: the page asks for one by itself
    std::atomic<int> refreshed = 0;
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
                const bool reads = what["do"] == "now", fresh = what["do"] == "refresh";
                if (fresh) ++refreshed;
                if (fresh && quick) {
                    now["last"] = QJsonObject{{"what", "refresh"}, {"name", ""}, {"done", true}, {"said", "the marketplace is up to date"}};
                    (void)!::write(one, "{\"done\":true}\n", 14);
                    ::close(one);
                    continue;
                }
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
    void without(const char* key) {
        const std::lock_guard lock(mutex);
        now.remove(key);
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

// What the test asks of the page, put into it once more each time it begins anew. `at`: what a person reads, as one line; `press`: a button by its
// words or its name; `faults`: what is wrong with the subject that is open, measured as the engine has it drawn.
static const char* const Tools = R"js((() => {
    if (!document.querySelector('#subjects button')) return 'not yet'
    const all = (what, of = document) => [...of.querySelectorAll(what)], line = e => (e?.innerText ?? '').replace(/\s+/g, ' ').trim()
    const named = b => b.getAttribute('aria-label') || line(b), card = () => document.getElementById('card')
    const seen = e => e.checkVisibility({visibilityProperty: true, opacityProperty: true})
    globalThis.T = {
        subjects: () => all('#subjects button').map(named).join(),
        open: () => line(document.querySelector('#subjects [aria-pressed=true]')) || (b => b ? named(b) : "none")(document.querySelector("#subjects [aria-pressed=true]")),
        go: name => (b => b ? (b.click(), 'ok') : 'no subject')(all('#subjects button').find(b => named(b) === name)),
        body: () => line(document.querySelector('#card .body')), head: () => line(document.querySelector('#card .head')),
        buttons: (of = card()) => all('button', of).filter(seen).map(b => named(b) + (b.disabled ? ' off' : '')).join('|'),
        find: (words, of = card()) => all('button', of).filter(seen).find(b => named(b) === words || line(b.querySelector(b.classList.contains('sw') ? 'b' : 'span')) === words && !b.classList.contains('open')),
        press: (words, of = card()) => (b => !b ? 'no button' : b.disabled ? 'off' : (b.click(), 'ok'))(T.find(words, of)),
        tile: name => document.querySelector(`[data-tile="${name}"]`),
        told: name => (t => t ? [line(t.querySelector('.t')), line(t.querySelector('.open > :last-child')), T.buttons(t).split('|').slice(1).join('|')].join('|') : 'none')(T.tile(name)),
        on: title => (b => b ? b.getAttribute('aria-checked') : 'none')(all('.sw').find(b => line(b.querySelector('b')) === title)),
        switched: () => document.querySelector('#card .onoff')?.ariaChecked ?? 'none',
        lit: () => all('#card .chip[aria-pressed=true], #card .who[aria-pressed=true]').map(b => named(b)).join(),
        row: () => document.querySelector('#card .row'),
        slide: (name, to) => (i => (i.value = to, i.dispatchEvent(new Event('input', {bubbles: true})), i.dispatchEvent(new Event('change', {bubbles: true})), 'ok'))(all('input[type=range]').find(i => i.ariaLabel === name)),
        write: (key, text) => (i => (i.focus(), i.value = text, i.dispatchEvent(new Event('input', {bubbles: true})), 'ok'))(document.querySelector(`[data-text="${key}"]`)),
        ask: (path, body) => (globalThis.answer = null, __ninaTransport.call('', path, body).then(r => answer = r, e => answer = {gone: e.message}), 1),
    }
    // Where the words are seen: of a text that ends in dots after some lines, those lines.
    const box = e => { const r = document.createRange(); r.selectNodeContents(e); const at = r.getBoundingClientRect(), most = e.getBoundingClientRect()
        return getComputedStyle(e).webkitLineClamp === 'none' || at.bottom <= most.bottom ? at : new DOMRect(at.x, at.y, at.width, most.bottom - at.y) }
    const words = () => all('body *').filter(e => seen(e) && !e.closest('svg, .hint') && [...e.childNodes].some(n => n.nodeType === 3 && n.data.trim()))
    const canvas = document.createElement('canvas').getContext('2d', {willReadFrequently: true})
    const colour = css => { canvas.clearRect(0, 0, 1, 1); canvas.fillStyle = css; canvas.fillRect(0, 0, 1, 1); return [...canvas.getImageData(0, 0, 1, 1).data] }
    const light = c => c.slice(0, 3).map(v => v / 255).map(v => v <= .04045 ? v / 12.92 : ((v + .055) / 1.055) ** 2.4).reduce((s, v, i) => s + v * [.2126, .7152, .0722][i], 0)
    const contrast = (a, b) => { const [x, y] = [light(a), light(b)].sort((p, q) => q - p); return (x + .05) / (y + .05) }
    const ground = e => { for (; e; e = e.parentElement) { const c = colour(getComputedStyle(e).backgroundColor); if (c[3] === 255) return c } return [0, 0, 0] }
    T.faults = () => {
        const unit = parseFloat(getComputedStyle(document.documentElement).fontSize) / 10, out = [], page = {left: 0, right: innerWidth}, say = (what, e) => out.push(`${what}: ${(named(e) || e.className || e.id).slice(0, 40)}`)
        const texts = words()
        for (const e of texts) {
            const css = getComputedStyle(e), r = box(e)
            if (parseFloat(css.fontSize) < 18 * unit - .01) say(`letters of ${css.fontSize}`, e)
            if (!e.closest(':disabled') && contrast(colour(css.color), ground(e)) < 4.27) say(`contrast ${contrast(colour(css.color), ground(e)).toFixed(1)}`, e)
            // (4.27: words on the car's accent, tests/theme.)
            // Cut off across: by its own edge, unless it says so with dots, by the card's, or by the page's; what is in a row may go on beside.
            if (e.scrollWidth > e.clientWidth + 1 && css.overflowX === 'hidden' && css.textOverflow !== 'ellipsis') say('cut across', e)
            if (!e.closest('.row')) { const c = e.closest('#card, #side')?.getBoundingClientRect() ?? page; if (r.left < c.left - 1 || r.right > c.right + 1) say('out of its card', e) }
            // Cut off along: by whatever hides what is over and is not scrolled.
            for (let up = e.parentElement; up && up !== document.body; up = up.parentElement) {
                const at = getComputedStyle(up)
                if (at.overflowY === 'visible' || ['auto', 'scroll'].includes(at.overflowY)) continue
                const c = up.getBoundingClientRect()
                if (r.height && !up.closest('.tile') && (r.top < c.top - 2 || r.bottom > c.bottom + 2) && up.id !== 'card') say('cut below', e)
            }
        }
        for (const e of all('button, input, [role=slider]').filter(e => seen(e) && !e.closest('.hint') && !e.classList.contains('hint'))) {
            const r = e.getBoundingClientRect()
            if (r.width < 48 * unit - .5 || r.height < 48 * unit - .5) say(`a target of ${Math.round(r.width)}x${Math.round(r.height)}`, e)
        }
        // Nothing lies over another: words over words, and a button over a button.
        for (const row of all('.row')) { const r = row.getBoundingClientRect(), c = row.closest('.body').getBoundingClientRect(); if (r.left < c.left - 1 || r.right > c.right + 1) say('a row beyond its card', row) }
        const over = (a, b, slack) => Math.min(a.right, b.right) - Math.max(a.left, b.left) > slack && Math.min(a.bottom, b.bottom) - Math.max(a.top, b.top) > slack
        for (const [list, of, slack] of [[texts, box, 4 * unit], [all('#page button, #page input, #page [role=slider]').filter(e => seen(e) && !e.classList.contains('hint')), e => e.getBoundingClientRect(), 1]])
            for (let i = 0; i < list.length; ++i) for (let j = i + 1; j < list.length; ++j)
                if (!list[i].contains(list[j]) && !list[j].contains(list[i]) && over(of(list[i]), of(list[j]), slack)) say(`over "${(named(list[j]) || '').slice(0, 20)}"`, list[i])
        const body = document.querySelector('#card .body')
        if (T.whole && body.scrollHeight > body.clientHeight + 1) out.push(`more than the card holds: ${body.scrollHeight} of ${body.clientHeight}`)
        return [...new Set(out)].join('; ') || 'none'
    }
    return 'ok'
})())js";

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Market shop;
    Rig rig(argc, argv);
    // Nina's own picture is of her view's frames, in this car a picture of another's.
    Rig::need(QDir().mkpath(rig.root + "/her/graphite") && QFile::copy(rig.root + "/plugins/google/avatar.webp", rig.root + "/her/graphite/neutral.webp"));
    auto& mine = rig.plugin("settings");
    rig.plugin("google").env["IVX_GOOGLE_SIGN_IN"] = rig.root + "/no-sign-in.json";
    CHECK(rig.start() && rig.show(mine, "settings"));
    auto& core = *rig.core;
    // A command is one line, and to JavaScript U+2028 ends one too.
    const auto js = [&](const QString& what) { return core.ask("page settings " + QString(what).replace('\n', QChar(0x2028))); };
    const auto pause = [&](int ms) { rig.wait([] { return false; }, ms); };
    const auto says = [&](const QString& what, const QString& want, int ms = 15000) {
        const bool so = rig.wait([&] { return js(what) == want; }, ms);
        if (!so) qCritical() << what << js(what) << "and not" << want;
        return so;
    };
    const auto tools = [&] { return rig.wait([&] { return js(Tools) == "ok"; }, 15000); };
    const auto anew = [&] { js("(location.reload(), 1)"); pause(1500); return tools(); };
    const auto view = [&](const char* group, const char* subject) {
        return core.ask(QString("view settings ") + group) == "ok" && says("ivx.view", group) && says(QString("T.subjects().split(',').includes('%1')").arg(subject), "true") && js(QString("T.go('%1')").arg(subject)) == "ok";
    };
    const auto press = [&](const QString& words, const QString& of = "document.getElementById('card')") {
        const auto what = QString("T.press('%1', %2)").arg(words, of);
        const bool so = rig.wait([&] { return js(what) == "ok"; }, 8000);
        if (!so) qCritical() << "not pressed:" << words << js("T.buttons()");
        return so;
    };
    const auto grab = [&](const QString& name) { pause(120); return core.ask("grab settings " + name) == "ok"; };
    const auto asked = [&] {  // of her node, since it was asked last
        js("T.ask('/api/do', {action: 'test_asked'})");
        rig.wait([&] { return js("answer !== null") == "true"; });
        return js("answer.asked");
    };
    const auto size = [&](int w, int h) { return core.ask(QString("size settings %1 %2").arg(w).arg(h)) == "ok" && says("innerWidth + ' ' + innerHeight", QString("%1 %2").arg(w).arg(h)); };

    CHECK(size(960, 338) && tools());
    CHECK(js("location.pathname + location.search") == "/settings.html");
    CHECK(says("T.subjects()", "Person,Hearing you,Speaking up,Temperament,Sound bubble,Google,Marketplace,Updates,Car,Services,Skills,Persons,Appearance,Software", 15000));
    // One that comes later is there then.
    CHECK(rig.show(rig.plugin("counter"), "full") && core.ask("hide counter") == "ok" && rig.show(rig.plugin("google"), "full") && core.ask("hide google") == "ok");
    CHECK(core.ask("view settings plugins") == "ok" && says("T.subjects()", "Marketplace,Updates,Car,Services,Skills,Persons") && js("T.go('Skills')") == "ok" && says("!!T.tile('counter')", "true"));
    CHECK(js("performance.getEntriesByType('resource').filter(r => r.name.includes('/live/')).length") == "0" && js("[...document.querySelectorAll('*')].some(e => +getComputedStyle(e).zoom !== 1)") == "false");
    std::puts("PASS NS-01 the car's own page, at its own size, and nothing of Live's in it");

    CHECK(core.ask("view settings nina") == "ok" && says("T.subjects()", "Person,Hearing you,Speaking up,Temperament,Sound bubble,Google"));
    CHECK(core.ask("view settings system") == "ok" && says("T.subjects()", "Appearance,Software"));
    // Configure elsewhere leads to the plugin's settings in whichever group they are, as often as it is pressed.
    for (int twice = 0; twice < 2; ++twice) {
        js("(ivx.pointed({name: 'counter'}), 1)");
        CHECK(says("ivx.view + ' ' + T.open() + ' ' + T.head().split(' ')[0]", "plugins Skills Counter"));
        CHECK(core.ask("view settings nina") == "ok" && says("T.open()", "Person"));
    }
    std::puts("PASS NS-29 the subjects in three groups, Nina, Plugins, System; Configure goes to the group and the subject that has the plugin's settings");

    // What a person changes of who is here.
    asked();
    CHECK(says("T.lit()", "Nina") && js("document.querySelectorAll('.who').length") == "6");
    CHECK(press("Mira") && says("T.lit()", "Mira") && press("Voice") && says("T.head()", "Mira: voice"));
    CHECK(js("T.lit()") == "Own voice" && press("Cedar") && says("T.body().includes('Voice Cedar')", "true"));
    CHECK(press("Mood") && press("Playful") && says("T.body().includes('Mood Playful')", "true"));
    CHECK(press("Mood") && press("By her days") && says("T.body().includes('Mood By her days')", "true"));
    CHECK(press("Nina") && says("T.lit()", "Nina") && press("Outfit") && press("Weekend") && says("T.body().includes('Outfit Weekend')", "true"));
    CHECK(press("Her look") && press("Studio (calm)") && says("T.body().includes('Her look Studio (calm)')", "true"));
    CHECK(asked() == "persona Mira|persona_voice Mira Cedar|persona_hold Mira playful|persona_hold Mira |persona nina|persona_attire nina weekend|look studio");
    std::puts("PASS NS-12 who is here, her voice, mood, outfit and look are chosen in the page and asked of her as Live's cards ask them");

    CHECK(view("nina", "Hearing you") && says("T.on('Noise filter')", "false") && press("Noise filter") && says("T.on('Noise filter')", "true"));
    CHECK(!js("T.buttons()").contains("Restart her") && press("Sleeps until “Hey Nina”") && says("T.buttons().includes('Restart her')", "true") && js("T.body()").contains("Takes hold at her next start."));
    CHECK(press("Restart her") && rig.wait([&] { return asked().endsWith("plugin_restart"); }) && press("Sleeps until “Hey Nina”") && says("T.buttons().includes('Restart her')", "false"));
    asked();
    CHECK(view("nina", "Speaking up") && press("Quiet time") && says("T.head()", "A quiet time Remove") && says("T.body().includes('From − 22:00 + To − 07:00 +')", "true"));
    CHECK(press("From, later") && says("T.body().includes('22:30')", "true") && press("Sunday") && says("T.lit()", "Monday,Tuesday,Wednesday,Thursday,Friday,Saturday"));
    CHECK(press("Saturday") && says("T.lit()", "Monday,Tuesday,Wednesday,Thursday,Friday") && grab("span"));
    // It has a day at least: the last one stays, and the page says what to do instead.
    for (const char* day : {"Monday", "Tuesday", "Wednesday", "Thursday"}) CHECK(press(day));
    CHECK(says("T.lit()", "Friday") && press("Friday") && says("T.lit()", "Friday") && says("document.getElementById('card').innerText.includes('switch it off instead')", "true"));
    for (const char* day : {"Monday", "Tuesday", "Wednesday", "Thursday"}) CHECK(press(day));
    CHECK(says("T.lit()", "Monday,Tuesday,Wednesday,Thursday,Friday"));
    CHECK(press("In use") && says("T.on('In use')", "false") && press("Back") && says("T.body().includes('22:30 – 07:00 Weekdays Off')", "true"));
    CHECK(asked().endsWith("dnd_spans [{\"from\":\"22:30\",\"to\":\"07:00\",\"days\":[1,2,3,4,5],\"off\":true}]"));
    js("(document.querySelector('.span').click(), 1)");
    CHECK(press("Remove") && says("T.body().includes('22:30')", "false") && asked() == "dnd_spans []");
    CHECK(view("nina", "Temperament") && says("T.buttons()", "Defaults|Save off") && js("T.slide('Mood swing', .12)") == "ok" && says("T.buttons()", "Defaults|Save"));
    CHECK(press("Save") && says("T.buttons()", "Defaults|Save off") && says("T.body().includes('Mood swing 0.12')", "true"));
    CHECK(asked() == "temperament {\"weights\":[0.45,0.45,0.1],\"min_stay\":\"90m\",\"advantage\":0.12}" && press("Defaults") && says("T.body().includes('Mood swing 0.06')", "true"));
    std::puts("PASS NS-30 what wakes her, her quiet times and her temperament are asked of her as Live's cards ask them, and show what she kept");

    // A change reaches her node, and what she tells reaches the page; another plugin's does not.
    CHECK(view("nina", "Speaking up") && says("T.on('Do not disturb')", "false"));
    js("(globalThis.quiet = 0, __ninaTransport.stream().addEventListener('ev', m => quiet += JSON.parse(m.data).ev === 'settings'), 1)");
    CHECK(press("Do not disturb") && says("quiet > 0", "true") && says("T.on('Do not disturb')", "true"));
    js("(globalThis.heard = [], __ninaTransport.stream().addEventListener('ev', m => heard.push(JSON.parse(m.data))), 1)");
    CHECK(press("Greeting") && says("heard.length", "1") && says("heard[0].greet + ' ' + heard[0].dnd.on + ' ' + heard[0].wrong", "true true undefined") && says("T.on('Greeting')", "true"));
    std::puts("PASS NS-02 what the person changes reaches her node, and what her panel tells reaches the page; another card's does not");

    js("T.ask('/api/do', {action: 'test_long'})");
    CHECK(says("answer?.long?.length", "39980") && says("heard.at(-1).long?.length", "39970"));
    js("T.ask('/api/do', {action: 'x'.repeat(4000)})");
    CHECK(says("answer?.error", "too long for the car"));
    js("T.ask('/api/guest', {})");
    CHECK(says("answer?.error", "not in a car"));
    std::puts("PASS NS-03 an answer of 40 KB arrives whole, and so does an event; what cannot be asked is said to the page, not lost");

    js("(__ninaTransport.stream().dispatchEvent(new MessageEvent('ev', {data: JSON.stringify({ev: 'settings', greet: false})})), 1)");
    CHECK(says("T.on('Greeting')", "false"));
    js("T.ask('/api/do', {action: 'test_miss'})");
    CHECK(says("T.on('Greeting')", "true") && says("T.on('Do not disturb')", "true"));
    std::puts("PASS NS-04 an event is missed: all is told again");

    CHECK(rig.kill(mine) && says("T.on('Do not disturb')", "false") && says("ivx.available", "true"));
    CHECK(press("Greeting") && says("heard.at(-1).greet", "true") && says("T.on('Greeting')", "true"));
    std::puts("PASS NS-05 her process is killed: the page has the new one's state, and hears it");

    // What she does not take in this car is not on the page, and nothing in its place.
    js("T.ask('/api/do', {action: 'test_does', without: 'greet'})");
    CHECK(says("answer?.ok", "true"));
    js("(ivx.dispatchEvent(new CustomEvent('heard', {detail: {name: 'up', data: ''}})), 1)");
    CHECK(says("T.on('Greeting')", "none") && js("T.on('Do not disturb')") == "false");
    js("T.ask('/api/do', {action: 'test_does', without: 'bubble'})");
    CHECK(says("answer?.ok", "true"));
    js("(ivx.dispatchEvent(new CustomEvent('heard', {detail: {name: 'up', data: ''}})), 1)");
    CHECK(says("T.subjects()", "Person,Hearing you,Speaking up,Temperament,Google") && says("T.on('Greeting')", "true"));
    js("T.ask('/api/do', {action: 'test_does', without: ''})");
    CHECK(says("answer?.ok", "true"));
    js("(ivx.dispatchEvent(new CustomEvent('heard', {detail: {name: 'up', data: ''}})), 1)");
    CHECK(says("T.subjects()", "Person,Hearing you,Speaking up,Temperament,Sound bubble,Google"));
    std::puts("PASS NS-06 a control is there when she takes its action, and only then; a subject with none is not there");

    // The bubble: a finger turns the knob, and what she is sent is larger; let go, she says something as loud as that.
    asked();
    CHECK(view("nina", "Sound bubble") && says("T.body().includes('1.5 m carries')", "true"));
    const QString knob = "(r => [r.x + r.width / 2, r.y + r.height * .12].join(' '))(document.getElementById('knob').getBoundingClientRect())";
    CHECK(core.ask("drag settings page 60 30 " + js(knob)) == "ok");
    CHECK(rig.wait([&] { return js("parseFloat(document.querySelector('#knob strong').textContent) > 1.8") == "true"; }));
    const auto turned = asked();
    qInfo() << "the knob, turned to the right by a finger:" << turned << js("T.body()");
    CHECK(turned.startsWith("prefs {\"bubble\":") && turned.endsWith("}|sample") && turned.count('|') == 1);
    CHECK(says("document.getElementById('gain').textContent.endsWith('dB above least')", "true") && js("document.querySelectorAll('#plan circle').length") == "3");
    CHECK(press("Louder") && says("T.body().includes('2.0 m carries')", "true") && js("document.getElementById('gain').textContent") == "+6.0 dB above least" && press("Hear her"));
    CHECK(press("Fit to seat") && says("T.head()", "Fit it to your seat") && press("Farther") && says("T.body().includes('1.3 m')", "true") && press("Keep this distance"));
    CHECK(rig.wait([&] { return js("document.querySelectorAll('#plan circle').length") == "4"; }) && press("Fit to seat") && press("Forget 1 point") && says("T.buttons().includes('Forget')", "false") && press("Back"));
    CHECK(asked() == "louder|sample|bubble_here 1.3|bubble_reset");
    std::puts("PASS NS-28 the sound bubble at a size to be seen: its knob is turned by a finger, its distance and gain are hers, and it is fitted to a seat");

    // The plugins of a car without a marketplace.
    CHECK(view("plugins", "Skills") && says("T.told('counter')", "Installed||Settings"));
    CHECK(says("T.told('settings')", "Built in|Nina's own settings|Details") && says("T.told('recipes')", "Installed|What to cook|Details") && js("T.head()") == "3 installed Add plugins");
    CHECK(press("Add plugins") && says("T.open()", "Marketplace") && says("T.body()", "No marketplace can be reached from this car.") && js("T.buttons()") == "Check again" && js("T.go('Skills')") == "ok");
    std::puts("PASS NS-11 the car's plugins are tiles of their kind, Settings where a person can set something; their button leads to the Marketplace, and without one that is said");

    const auto kept = [&] { return js("(globalThis.has = null, ivx.call('settings_of', {name: 'counter'}).then(r => has = r.settings.step.value + ' ' + r.settings.down.value), 1)"), rig.wait([&] { return js("has") != "null"; }), js("has"); };
    CHECK(press("Settings", "T.tile('counter')") && says("T.head().startsWith('Counter')", "true"));
    pause(300);
    qInfo() << "the counter's settings:" << js("T.buttons()") << js("T.body()");
    CHECK(js("T.slide('Count by', 5)") == "ok" && rig.wait([&] { return kept() == "5 false"; }) && press("More") && rig.wait([&] { return kept() == "6 false"; }));
    js("(document.querySelector('#card .sw').click(), 1)");
    CHECK(rig.wait([&] { return kept() == "6 true"; }) && says("document.querySelector('#card .sw').getAttribute('aria-checked')", "true"));
    // Set by another than this page, it is there soon: IVI Core says that a plugin changed.
    js("(ivx.call('settings_of', {name: 'counter', set: {step: 7}}), 1)");
    CHECK(says("document.querySelector('#card input[type=range]').value", "7", 8000));
    js("(ivx.call('settings_of', {name: 'settings'}).then(() => has = 'came', () => has = 'none'), 1)");
    CHECK(says("has", "none"));
    std::puts("PASS NS-08 what a person can set of a car's plugin is on its page: kept by the plugin, and another's change is seen");

    // The real Google plugin, without a sign-in: IVI Core has its state for the settings, and lets them call what its page may; another's, no.
    CHECK(view("nina", "Google") && says("T.body()", "Nobody is signed in to Google in this car. The calendar and the tasks stay empty."));
    js("(globalThis.got = '', ivx.call('settings_of', {name: 'google', call: 'again'}).then(r => got += r.done, () => got += 'none').then(() => ivx.call('settings_of', {name: 'counter', call: 'more'})).then(() => got += ' came', () => got += ' none'), 1)");
    CHECK(says("got", "true none"));
    std::puts("PASS NS-36 the Google account's state is the real plugin's, over IVI Core; what is not opened from Settings alone is not called from there");

    // Every kind of field, and the plugin whose settings are a node of its own menu: IVI Core's answers are the test's here, as
    // no plugin of this rig has them all (tests/plugin:menus_ui_test, MB-15, has the real way to such a node and back).
    const QString fake = "(() => { const own = ivx.call; globalThis.sent = [];"
        " globalThis.projects = {headline: 'Plug in your phone', advice: 'Android Auto starts when your phone is connected by its cable.'}; globalThis.account = {phase: 'no sign-in', calendar: {phase: 'no sign-in', count: 0}, tasks: {phase: 'no sign-in', count: 0}};"
        " const face = (hair, skin, dress, ground) => 'data:image/svg+xml,' + encodeURIComponent(`<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 80 100\"><path fill=\"${ground}\" d=\"M0 0h80v100H0z\"/><path fill=\"${hair}\" d=\"M18 74V34a22 24 0 0 1 44 0v40z\"/><path fill=\"${dress}\" d=\"M6 100c2-20 16-28 34-28s32 8 34 28z\"/><path fill=\"${skin}\" d=\"M33 54h14v18q-7 7-14 0z\"/><ellipse fill=\"${skin}\" cx=\"40\" cy=\"40\" rx=\"15\" ry=\"19\"/><path fill=\"${hair}\" d=\"M24 36q4-18 16-18t16 18q-8-10-16-10t-16 10z\"/></svg>`);"
        " const is = {unit: {kind: 'choice', options: ['km', 'miles', 'nautical'], value: 'km', default: 'km'}, home: {kind: 'text', value: '12 Elm Street', default: ''}, feed: {kind: 'url', value: '', default: 'https://news.example/feed'},"
        "   far: {kind: 'number', min: 0, max: 500, value: 120, default: 100}, tell: {kind: 'toggle', value: true, default: true}};"
        " const declared = [['unit', 'Distances'], ['home', 'Start from'], ['feed', 'Address'], ['far', 'How far', 'km'], ['tell', 'Say each turn']].map(([key, label, unit]) => ({key, label, unit, note: key === 'tell' ? 'She says it early enough' : ''}));"
        " const one = (name, category, more) => ({name, version: '1.0.0', category, about: 'What it is for, in a few words of its maker', state: 'ready', why: '', process: true, settings: false, removable: true, off: false, ...more});"
        " const more = [one('navigation', 'navigation', {settings: true}), one('android-auto', 'phone', {settings: true, off: undefined}), one('phone', 'phone', {state: 'stopped', why: 'its process ended three times'}), one('diagnostics', 'management/devices'),"
        "   ...['weather', 'feeds', 'web-radio', 'videos', 'tides'].map(name => one(name, 'services/information', name === 'feeds' ? {avatar: '/nowhere.png', title: 'News'} : {})),"
        "   ...[['mira', '#5b3a29', '#e8b998', '#2aa198', '#d9c7a8'], ['teo', '#2b2b2b', '#c98f68', '#6c71c4', '#b8c9c4'], ['ada', '#b8532a', '#f0cbb0', '#859900', '#e2d6c2']].map(([name, ...of]) => one('persona-' + name, 'persons', {process: false, avatar: face(...of), about: 'Stands in for Nina'}))];"
        " ivx.call = async (what, given) => { if (what === 'plugins') { const all = await own.call(ivx, what, given); return {plugins: [...all.plugins, ...more]} }"
        "   if (what === 'plugin_switch') { sent.push(what + ' ' + JSON.stringify(given)); const at = more.find(m => m.name === given.name); if (at.name === 'videos') return {done: false, said: 'only while the car is parked'}; at.off = !given.on; at.state = given.on ? 'ready' : 'off'; return {done: true, said: ''} }"
        "   if (what === 'settings_of' && given.name === 'google') { if (given.call) { sent.push('google ' + given.call); return {done: true} } return {declared: [], settings: {}, state: structuredClone(account)} }"
        "   if (what === 'settings_of' && given.name === 'android-auto') { if (given.call) { sent.push('android-auto ' + given.call); projects = {headline: 'Starting Android Auto', advice: 'Your phone may ask you to allow it.'}; return {done: true} } return {declared: [], settings: {}, state: structuredClone(projects)} }"
        "   if (what === 'settings_of' && given.name === 'navigation') { sent.push(JSON.stringify(given)); if (given.set) for (const [k, v] of Object.entries(given.set)) { if (v === 'wrong') return {done: false, wrong: k}; is[k].value = v }"
        "     if (given.set || given.open) return {done: true}; return {declared, settings: structuredClone(is), panel: {name: 'Maps'}} }"
        "   return own.call(ivx, what, given) };"
        " ivx.dispatchEvent(new CustomEvent('others')); return 1 })()";
    CHECK(js(fake) == "1" && view("plugins", "Car") && says("T.told('phone')", "Stopped|What it is for, in a few words of its maker|Restart"));
    CHECK(press("Settings", "T.tile('navigation')") && says("T.buttons().includes('Maps')", "true") && press("Maps") && says("sent.at(-1)", "{\"name\":\"navigation\",\"open\":true}"));
    CHECK(press("Distances") && says("T.head()", "Navigation: Distances") && js("T.lit()") == "km" && press("miles") && says("T.body().includes('Distances miles')", "true"));
    CHECK(js("T.slide('How far (km)', 250)") == "ok" && says("T.body().includes('How far (km) 250')", "true") && press("Say each turn") && says("T.on('Say each turn')", "false"));
    CHECK(js("document.querySelector('[data-text=\"navigation.home\"]').disabled") == "true" && js("document.querySelector('[data-text=\"navigation.home\"]').placeholder") == "Park the car to type");
    std::puts("PASS NS-31 a plugin's fields: a switch, a number, one of a list; its settings that are a node of its own menu have a button that opens it; what is typed waits for the car to be parked");

    // Parked: the keys take the lower half of the screen (System UI), and the field that is typed in stands above them.
    CHECK(core.ask("parked yes") == "ok" && says("ivx.typing", "true") && says("document.querySelector('[data-text=\"navigation.home\"]').disabled", "false"));
    js("(document.querySelector('[data-text=\"navigation.home\"]').scrollIntoView({block: 'center'}), 1)");
    pause(300);
    CHECK(core.ask("touch settings " + js("(r => [r.x + 60, r.y + r.height / 2].join(' '))(document.querySelector('[data-text=\"navigation.home\"]').getBoundingClientRect())")) == "ok");
    CHECK(says("document.activeElement.dataset.text", "navigation.home") && says("document.querySelector('[data-text=\"navigation.home\"]').getBoundingClientRect().bottom <= 138", "true"));
    CHECK(js("(r => r.bottom <= 138 && r.height >= 48)(document.activeElement.parentElement.querySelector('.go').getBoundingClientRect())") == "true" && js("T.faults()") == "none" && grab("typing"));
    js("(document.activeElement.select(), 1)");
    CHECK(core.ask("type Mill") == "ok" && says("document.activeElement.value", "Mill"));
    js("(ivx.call('settings_of', {name: 'navigation', set: {far: 130}}).then(() => ivx.dispatchEvent(new CustomEvent('others'))), 1)");   // what comes meanwhile takes nothing from under the fingers
    pause(2500);
    CHECK(js("document.activeElement.value") == "Mill" && core.ask("touch settings " + js("(r => [r.x + r.width / 2, r.y + r.height / 2].join(' '))(document.activeElement.parentElement.querySelector('.go').getBoundingClientRect())")) == "ok");
    CHECK(says("sent.filter(s => s.includes('home')).at(-1)", "{\"name\":\"navigation\",\"set\":{\"home\":\"Mill\"}}") && says("document.querySelector('#card .head').checkVisibility()", "true") && says("document.querySelector('[data-text=\"navigation.home\"]').value", "Mill"));
    CHECK(js("T.write('navigation.feed', 'wrong')") == "ok" && js("(document.activeElement.parentElement.querySelector('.go').click(), 1)") == "1" && says("T.body().includes('Address: not taken')", "true") && js("document.querySelector('[data-text=\"navigation.feed\"]').value") == "wrong");
    CHECK(core.ask("parked no") == "ok" && says("ivx.typing", "false"));
    std::puts("PASS NS-32 what is typed stands above the keys with its button, stays while the car's plugins change, and is kept or refused with a word");

    // Every plugin opened has the same head: Test, the switch, Update, Uninstall. Off it stays installed. Where the car says nothing of a switch there is none.
    CHECK(js("T.go('Services')") == "ok" && js("(T.tile('weather').querySelector('.open').click(), 1)") == "1" && says("T.head()", "Weather 1.0.0 Test On") && js("T.switched()") == "true");
    CHECK(press("Weather") && says("T.switched()", "false") && js("sent.filter(s => s.startsWith('plugin_switch')).at(-1)") == "plugin_switch {\"name\":\"weather\",\"on\":false}" && says("T.body().endsWith('Off: its page is closed and Nina does not use it. It stays installed.')", "true") && js("T.buttons()") == "Back|Weather");
    CHECK(press("Back") && says("T.told('weather')", "Off|What it is for, in a few words of its maker|Details") && js("(T.tile('weather').querySelector('.open').click(), 1)") == "1" && press("Weather") && says("T.switched()", "true") && js("sent.filter(s => s.startsWith('plugin_switch')).at(-1)") == "plugin_switch {\"name\":\"weather\",\"on\":true}");
    CHECK(press("Back") && js("(T.tile('videos').querySelector('.open').click(), 1)") == "1" && press("Videos") && says("T.body().endsWith('Only while the car is parked.')", "true") && js("T.switched()") == "true");
    CHECK(js("T.go('Car')") == "ok" && js("(T.tile('android-auto').querySelector('.open').click(), 1)") == "1" && says("T.buttons()", "Back|Test") && js("T.switched()") == "none" && js("T.head()") == "Android Auto 1.0.0 Test");
    std::puts("PASS NS-35 a plugin is switched off and on by the car's plugin_switch; refused, it says why and stays; no switch where the car has none");

    // One without a button in the bar and without settings says here how it is, in its own words, with what it offers a person to press.
    CHECK(says("T.body()", "What it is for, in a few words of its maker. Plug in your phone. Android Auto starts when your phone is connected by its cable."));
    js("(projects = {headline: 'Disconnected', advice: 'Your phone is <still> plugged in.', offer: {call: 'connect', name: 'Connect'}}, ivx.dispatchEvent(new CustomEvent('others')), 1)");
    CHECK(says("T.buttons()", "Back|Test|Connect") && js("T.body()").contains("Disconnected. Your phone is <still> plugged in.") && grab("projection") && press("Connect"));
    CHECK(says("T.body()", "What it is for, in a few words of its maker. Starting Android Auto. Your phone may ask you to allow it.") && js("sent.includes('android-auto connect')") == "true");
    std::puts("PASS NS-37 a plugin without a button in the bar says in the settings how it is, and a person presses there what it offers");

    // A picture of its own on its tile and beside its name; without one, or with one that does not load, the sign of its kind on a ground.
    CHECK(js("T.go('Persons')") == "ok" && says("T.told('persona-mira')", "Installed|Stands in for Nina|Details") && js("T.head()") == "3 installed Add plugins");
    CHECK(says("[...document.querySelectorAll('.tile .ava')].map(a => { const i = a.querySelector('img'), r = a.getBoundingClientRect(); return [r.width, r.height, getComputedStyle(a).borderRadius, i?.complete && i.naturalWidth > 0] }).join(' ')", "44,44,12px,true 44,44,12px,true 44,44,12px,true"));
    CHECK(js("(T.tile('persona-mira').querySelector('.open').click(), 1)") == "1" && says("T.head()", "Mira 1.0.0 Test On") && js("!!document.querySelector('.head .ava img') && !!document.querySelector('.pers .face img')") == "true");
    asked();
    CHECK(press("Let Mira stand in") && says("T.find('Mira is here')?.disabled", "true") && asked() == "persona Mira");
    CHECK(js("T.go('Services')") == "ok" && js("['feeds', 'web-radio'].map(n => T.tile(n).querySelector('b').innerText).join()") == "News,Web Radio" && says("!!T.tile('feeds').querySelector('.ava svg') && !T.tile('feeds').querySelector('img')", "true"));
    CHECK(view("nina", "Person") && js("T.lit()") == "Mira" && js("document.querySelectorAll('.who').length + ' ' + document.querySelectorAll('.who img').length") == "6 4" && says("(i => i.complete && i.naturalWidth)(document.querySelector('.who img'))", "128") && press("Nina") && says("T.lit()", "Nina"));
    // One who was chosen and is not installed is waited for: that is said, with the way to the Marketplace.
    js("T.ask('/api/state')");
    CHECK(says("!!answer?.facts?.personas?.list", "true"));
    js("(globalThis.tell = more => __ninaTransport.stream().dispatchEvent(new MessageEvent('ev', {data: JSON.stringify({ev: 'personas', ...answer.facts.personas, ...more})})), tell({waits_for: 'elio'}), 1)");
    CHECK(says("T.body().includes('Elio is not installed. Nina is here until then. Marketplace')", "true") && js("(T.whole = true, T.faults())") == "none" && grab("person-waits"));
    js("(tell({}), 1)");
    CHECK(says("T.body().includes('is not installed')", "false"));
    js("(tell({waits_for: 'elio'}), 1)");
    CHECK(press("Marketplace") && says("ivx.view + ' ' + T.open()", "plugins Marketplace"));
    // It is in the look that was chosen for her; where that is not served, as nothing of hers is on a desktop, her letter stands there.
    const auto her = "(w => w.textContent + !!w.querySelector('img'))(document.querySelector('.who'))";
    js("T.ask('/api/do', {action: 'look', arg: 'studio'})");
    CHECK(view("nina", "Person") && says(her, "NNinafalse"));
    js("T.ask('/api/do', {action: 'look', arg: 'auto'})");
    CHECK(says(her, "NNinatrue"));
    std::puts("PASS NS-34 a plugin has its own picture on its tile and beside its name, else the sign of its kind; Person shows the persons who are there, with their pictures, and who is waited for");

    // Google among Nina's is the person's account, as the plugin says it; among the Services it is a plugin like any other that comes with the car.
    CHECK(view("nina", "Google") && says("T.body()", "Nobody is signed in to Google in this car. The calendar and the tasks stay empty.") && js("T.buttons()") == "" && js("T.head()") == "Calendar and tasks" && grab("google-none"));
    js("(Object.assign(account, {phase: 'well', calendar: {phase: 'well', count: 12, minutes_ago: 3}, tasks: {phase: 'well', count: 1, minutes_ago: 0}}), ivx.dispatchEvent(new CustomEvent('others')), 1)");
    CHECK(says("T.body()", "Signed in, and it answers. Calendar 12 events in the next month, read 3 min ago Tasks 1 open task, read just now Check again") && press("Check again") && says("sent.includes('google again')", "true"));
    js("(Object.assign(account, {phase: 'unreachable', calendar: {phase: 'unreachable', count: 12, minutes_ago: 48}, tasks: {phase: 'unreachable', count: 0}}), ivx.dispatchEvent(new CustomEvent('others')), 1)");
    CHECK(says("T.body()", "Google cannot be reached now. Calendar 12 events in the next month, read 48 min ago Tasks Not read yet Check again"));
    js("(Object.assign(account, {phase: 'ended'}), ivx.dispatchEvent(new CustomEvent('others')), 1)");
    CHECK(says("T.body()", "The Google sign-in has ended. The calendar and the tasks went with it. Check again"));
    js("(Object.assign(account, {phase: 'asking'}), ivx.dispatchEvent(new CustomEvent('others')), 1)");
    CHECK(says("T.body()", "Asking Google… What was read before stays. Check again") && js("T.buttons()") == "Check again off");
    CHECK(view("plugins", "Services") && js("(T.tile('google').querySelector('.open').click(), 1)") == "1" && says("T.buttons()", "Back|Test|Google account") && js("T.body()").endsWith("It comes with the car: always on, updated, never uninstalled."));
    CHECK(press("Google account") && says("ivx.view + ' ' + T.open()", "nina Google"));
    std::puts("PASS NS-33 Google among Nina's is the account, as the plugin says it, and its plugin among the Services leads there");

    // The right dial: along what flows sideways, down what is longer than the card, and past the end to the next subject; the shell is told whether it has somewhere to go.
    js("(globalThis.looks = [], (own => ivx.look = at => (at.rest && looks.push(at.rest.join('')), own.call(ivx, at)))(ivx.look), 1)");
    CHECK(view("plugins", "Services") && says("T.row().scrollWidth > T.row().clientWidth", "true"));
    pause(800);
    CHECK(js("document.querySelector('.hint.n').classList.contains('more') + ' ' + document.querySelector('.hint.l').classList.contains('more')") == "true false");
    js("(ivx.turned({dial: 'right', by: 1}), 1)");
    CHECK(says("Math.round(T.row().scrollLeft) > 100 && document.querySelector('.hint.l').classList.contains('more')", "true"));
    // It stands at a whole tile, clear of the sign.
    pause(800);
    CHECK(js("[...document.querySelectorAll('.tile')].some(t => Math.abs(t.getBoundingClientRect().left - T.row().getBoundingClientRect().left - 56) < 2)") == "true" || js("Math.abs(T.row().scrollLeft - T.row().scrollWidth + T.row().clientWidth) < 2") == "true");
    for (int i = 0; i < 9 && js("T.open()") != "Persons"; ++i) js("(ivx.turned({dial: 'in', by: 1}), 1)"), pause(700);
    CHECK(js("T.open()") == "Persons" && says("looks.at(-1)", "10"));
    for (int i = 0; i < 12 && js("T.open()") != "Marketplace"; ++i) js("(ivx.turned({dial: 'right', by: -1}), 1)"), pause(700);
    CHECK(js("T.open()") == "Marketplace" && says("looks.at(-1)[0]", "0"));
    // A finger takes the row along, and presses nothing.
    CHECK(js("T.go('Services')") == "ok");
    pause(500);
    js("(globalThis.clicked = 0, addEventListener('click', () => ++clicked, true), 1)");
    CHECK(core.ask("drag settings page -260 0 600 200") == "ok" && says("T.row().scrollLeft > 100", "true") && js("clicked") == "0" && js("T.open()") == "Services");
    CHECK(press("Further along the row"));
    std::puts("PASS NS-09 the right dial goes along the row, down the page and on to the next subject, a finger takes the row along; signs and the shell know where there is more");

    // Every subject, in every place that the page can have, by day and by night: letters of 18 and targets of 48 at least at 1280x400, nothing cut
    // off, nothing over another, each text to be read on its ground; and at the car's two sizes the whole subject is in the card.
    shop.tell({{"there", true}, {"valid", true}, {"source", QJsonObject{{"server", ""}, {"number", 0}, {"valid", false}}}, {"plugins", QJsonArray{
        QJsonObject{{"name", "counter"}, {"category", "skills"}, {"about", "What it is"}, {"version", "0.10.0"}}, QJsonObject{{"name", "navigation"}, {"category", "navigation"}, {"about", "What it is"}, {"version", "1.1.0"}},
        QJsonObject{{"name", "parking"}, {"category", "navigation"}, {"about", "Where there is a place, and what it costs"}, {"version", "1.0.0"}},
        QJsonObject{{"name", "podcasts"}, {"category", "services/information"}, {"about", "Shows you follow, for the road"}, {"version", "0.1.4"}}, QJsonObject{{"name", "phrasebook"}, {"category", "words"}, {"about", "Short phrases for a trip abroad"}, {"version", "0.1.1"}},
        QJsonObject{{"name", "persona-nora"}, {"category", "persons"}, {"about", "Calm, and quick to laugh"}, {"version", "1.0.0"}}}}});
    js("T.ask('/api/do', {action: 'dnd_spans', arg: JSON.stringify([{from: '22:00', to: '07:00'}, {from: '13:00', to: '14:30', days: [1, 2, 3, 4, 5]}, {from: '09:00', to: '11:00', days: [0, 6], off: true}])})");
    CHECK(anew() && js(fake) == "1");
    js("(Object.assign(account, {phase: 'well', calendar: {phase: 'well', count: 12, minutes_ago: 3}, tasks: {phase: 'well', count: 5, minutes_ago: 3}}), ivx.dispatchEvent(new CustomEvent('others')), 1)");
    CHECK(view("plugins", "Services") && says("!!T.tile('weather')", "true") && js("(T.tile('weather').querySelector('.open').click(), 1)") == "1" && press("Weather") && says("T.switched()", "false"));
    struct Place { int w, h; const char* name; bool whole; };
    for (const auto& [w, h, name, whole] : {Place{960, 338, "", true}, Place{1440, 627, "-1920", true}, Place{455, 338, "-455", false}, Place{682, 627, "-682", false}, Place{450, 800, "-450x800", false}}) {
        CHECK(size(w, h));
        CHECK(says("Math.round(parseFloat(getComputedStyle(document.documentElement).fontSize) * 10) / 10", w >= 682 && h > 600 ? "15" : "10"));
        
        for (const char* mode : {"night", "day"}) {
            CHECK(core.ask(QString("mode ") + mode) == "ok" && says("ivx.mode", mode));
            for (const auto& [group, subjects] : {std::pair{"nina", QStringList{"Person", "Hearing you", "Speaking up", "Temperament", "Sound bubble", "Google"}}, {"plugins", {"Marketplace", "Updates", "Car", "Services", "Skills", "Persons"}}, {"system", {"Appearance", "Software"}}})
                for (const auto& subject : subjects) {
                    CHECK(view(group, qPrintable(subject)));
                    CHECK(grab(QString("%1%2-%3").arg(QString(subject).toLower().replace(' ', '-'), name, mode)));
                    js(QString("(T.whole = %1, 1)").arg(whole ? "true" : "false"));
                    const auto wrong = js("T.faults()");
                    if (wrong != "none") qCritical() << w << h << mode << subject << wrong;
                    CHECK(wrong == "none");
                    // Upright, a list stands in two columns with nothing beside; else it is one row.
                    if (subject == "Services" || subject == "Persons" || subject == "Person")
                        CHECK(js("(all => new Set(all.map(a => Math.round(a.getBoundingClientRect().left))).size + ' ' + (new Set(all.map(a => Math.round(a.getBoundingClientRect().top))).size > 1) + ' ' + [...document.querySelectorAll('#card .hint.more')].length)([...document.querySelectorAll('.tile, .who')])").startsWith("2 true 0") == (h == 800));
                    if (subject == "Person" || subject == "Speaking up" || subject == "Sound bubble" || subject == "Marketplace" || subject == "Car" || subject == "Services" || subject == "Persons") {     // and what opens in it
                        CHECK(subject == "Person" ? press("Voice") : subject == "Speaking up" ? js("(document.querySelector('.span').click(), 1)") == "1" : subject == "Sound bubble" ? press("Fit to seat") : subject == "Marketplace" ? press("Sources")
                            : js(QString("(T.tile('%1').querySelector('.open').click(), 1)").arg(subject == "Car" ? "navigation" : subject == "Services" ? "weather" : "persona-mira")) == "1");
                        js(QString("(T.whole = %1, 1)").arg(whole && subject != "Car" ? "true" : "false"));   // as many fields as a plugin has: those scroll
                        CHECK(grab(QString("%1-open%2-%3").arg(QString(subject).toLower().replace(' ', '-'), name, mode)));
                        const auto open = js("T.faults()");
                        if (subject == "Car") CHECK(js("(top => top(T.find('Maps')) === top(document.querySelector('.fields .field')))(a => Math.round(a.getBoundingClientRect().top))") == (whole ? "true" : "false"));
                        if (open != "none") qCritical() << w << h << mode << subject << "open" << open;
                        CHECK(open == "none");
                    }
                }
        }
    }
    // Where it is narrow the subjects are their signs, and the open one says its name.
    CHECK(size(455, 338) && view("nina", "Hearing you") && js("document.querySelector('#subjects button span').checkVisibility()") == "false" && js("T.head()").startsWith("Hearing you"));
    CHECK(size(960, 338) && core.ask("mode night") == "ok" && says("ivx.mode", "night"));
    std::puts("PASS NS-24 every subject by day and by night, at 1280x400 and 1920x720, beside a pane and in an upright window: letters of 18 and targets of 48 at least, "
              "nothing cut off or over another, every text to be read on its ground");

    // The marketplace: updates by themselves, and what can be had among its own kind.
    const auto offer = [](const char* name, const char* version) { return QJsonObject{{"name", name}, {"category", "services/information"}, {"about", "What it is"}, {"version", version}}; };
    shop.without("source");
    shop.tell({{"plugins", QJsonArray{offer("tides", "1.2.0"), offer("counter", "0.10.0"), offer("settings", "0.3.0"), offer("elsewhere", "")}}});
    CHECK(anew() && view("plugins", "Marketplace") && says("T.told('tides')", "Services|What it is|Install") && js("T.told('elsewhere')") == "none" && js("T.told('counter')") == "none" && says("T.head()", "1 you can install · Checked just now Sources Check again"));
    CHECK(js("T.go('Services')") == "ok" && js("T.told('tides')") == "none" && js("T.go('Skills')") == "ok" && says("T.told('counter')", "Update||Update") && says("T.told('settings')", "Update|Nina's own settings|Update") && js("T.told('recipes')") == "Installed|What to cook|Details");
    // Its own version is whatever this build has: a release must not make the test wrong.
    CHECK(js("T.go('Updates')") == "ok" && says("T.body().replace(/Settings [0-9.]+ to/, 'Settings NOW to')", "Counter 0.1.0 to 0.10.0 Update Settings NOW to 0.3.0 Update"));
    CHECK(js("T.go('Skills')") == "ok" && js("(T.tile('settings').querySelector('.open').click(), 1)") == "1" && says("T.buttons()", "Back|Test|Update") && js("T.body()").endsWith("never uninstalled.") && press("Back"));
    js("(T.tile('counter').querySelector('.open').click(), 1)");
    CHECK(says("T.buttons().startsWith('Back|Test|Counter|Update|Uninstall')", "true") && press("Back"));   // it runs well: no Restart
    CHECK(js("T.go('Marketplace')") == "ok" && js("(T.tile('tides').querySelector('.open').click(), 1)") == "1" && says("T.head() + ' ' + T.body()", "Tides 1.2.0 Install What it is. From this car’s marketplace.") && press("Back"));
    CHECK(press("Sources") && says("T.body()", "This car’s marketplace Official; every package is signed") && js("T.buttons()") == "Back" && press("Back") && says("T.head()", "1 you can install · Checked just now Sources Check again"));
    std::puts("PASS NS-14 the Marketplace has what can be installed and is not yet, and Sources; Update and Uninstall are at the plugin; what comes with the car has no Uninstall, what does not fit is not there");

    // Opened, the Marketplace asks for its list anew, and shows the old one meanwhile; not again within three minutes. Its head says how old the list is.
    shop.quick = false;
    const int asks = shop.refreshed;
    CHECK(anew() && view("plugins", "Marketplace") && says("T.head()", "1 you can install · Checking… Sources Check again") && js("!!T.tile('tides')") == "true" && shop.refreshed == asks + 1);
    shop.tell({{"plugins", QJsonArray{offer("tides", "1.2.0"), offer("counter", "0.10.0"), offer("settings", "0.3.0"), offer("lately", "1.0.0"), offer("elsewhere", "")}}});
    shop.did(true, "the marketplace is up to date");
    CHECK(says("T.head()", "2 you can install · Checked just now Sources Check again") && js("!!T.tile('lately')") == "true");
    js("(globalThis.real = Date.now, Date.now = () => real() + 4 * 60000, 1)");
    CHECK(js("T.go('Car')") == "ok" && js("T.go('Marketplace')") == "ok" && says("T.head()", "2 you can install · Checked 4 min ago Sources Check again") && shop.refreshed == asks + 1);
    CHECK(press("Check again") && says("T.head()", "2 you can install · Checking… Sources Check again"));
    shop.did(false, "the marketplace cannot be reached: no network");
    CHECK(says("T.head()", "2 you can install · The marketplace cannot be reached: no network. Sources Check again") && js("!!T.tile('tides')") == "true" && js("T.go('Updates')") == "ok" && says("T.head()", "The marketplace cannot be reached: no network. Check again"));
    shop.quick = true;
    shop.tell({{"plugins", QJsonArray{offer("tides", "1.2.0"), offer("counter", "0.10.0"), offer("settings", "0.3.0"), offer("elsewhere", "")}}});
    CHECK(anew());
    {
        const std::lock_guard lock(shop.mutex);
        shop.asked.clear();
    }
    std::puts("PASS NS-37 the Marketplace, opened, asks for its list anew and shows the old one meanwhile; its head says how old it is, or why no newer one came");

    shop.refuse = {{"done", false}, {"said", "only while the car is parked"}};
    CHECK(view("plugins", "Marketplace") && says("T.head()", "1 you can install · Checked just now Sources Check again") && press("Install", "T.tile('tides')") && says("T.told('tides')", "Services|Only while the car is parked.|Install") && shop.all() == "install tides");
    CHECK(press("Install", "T.tile('tides')") && says("T.told('tides')", "Installing…|What it is|Installing… off") && rig.wait([&] { return shop.all() == "install tides|install tides"; }));
    pause(2500);
    CHECK(js("T.told('tides')") == "Installing…|What it is|Installing… off");
    shop.did(false, "refused: rights on the vehicle that are not its own");
    CHECK(says("T.told('tides')", "Services|Refused: rights on the vehicle that are not its own.|Install"));
    pause(6500);
    CHECK(js("T.told('tides')") == "Services|Refused: rights on the vehicle that are not its own.|Install");
    CHECK(js("T.go('Updates')") == "ok" && says("T.body().startsWith('Counter')", "true") && press("Update") && says("T.body().startsWith('Counter Installing…')", "true") && rig.wait([&] { return shop.all().endsWith("|install counter"); }));
    shop.did(true, "counter 0.10.0 installed");
    CHECK(js("T.go('Marketplace')") == "ok" && says("T.head()", "Counter is installed. Checked just now Sources Check again") && js("T.go('Skills')") == "ok" && says("T.told('counter')", "Update|Installed.|Update"));   // the test's marketplace lays nothing
    js("(T.tile('counter').querySelector('.open').click(), 1)");
    CHECK(press("Uninstall") && says("T.buttons().includes('Sure?')", "true") && !shop.all().contains("remove") && press("Sure?") && rig.wait([&] { return shop.all().endsWith("|remove counter"); }));
    shop.did(true, "counter removed");
    CHECK(says("T.head()", "3 installed Add plugins"));   // back to the list
    // The listing has something else now, and is out of date the next time.
    shop.quick = false;
    CHECK(js("T.go('Updates')") == "ok" && press("Check again") && says("T.head()", "Checking… Check again") && rig.wait([&] { return shop.all().endsWith("|refresh "); }));
    shop.tell({{"plugins", QJsonArray{offer("news", "1.0.0"), offer("counter", "0.0.9")}}});
    shop.did(true, "the marketplace is up to date");
    CHECK(says("T.body()", "Every plugin is up to date.") && js("T.go('Marketplace')") == "ok" && says("T.told('news')", "Services|What it is|Install") && js("T.told('tides')") == "none");
    CHECK(js("T.go('Updates')") == "ok" && press("Check again") && rig.wait([&] { return shop.all().endsWith("|refresh |refresh "); }));
    shop.tell({{"valid", false}});
    shop.did(true, "the marketplace's listing is out of date");
    CHECK(says("T.body().includes('out of date')", "true") && js("T.go('Marketplace')") == "ok" && says("T.body().includes('out of date')", "true"));
    shop.quick = true;
    std::puts("PASS NS-15 what a person presses is asked with the plugin's name alone; its tile waits, and says what came of it in the installer's words; what is removed is asked twice");

    CHECK(js("T.go('Skills')") == "ok");
    js("(T.tile('counter').querySelector('.open').click(), 1)");
    CHECK(press("Test") && says("T.body().endsWith('Counter is ready.')", "true"));
    js("(ivx.call('plugin_restart', {name: 'counter'}).then(r => globalThis.done = r.done), 1)");
    const auto old = rig.life(rig.plugin("counter"));
    CHECK(rig.anew(rig.plugin("counter"), old));
    std::puts("PASS NS-16 Test says whether the plugin is ready, and Restart is the car's");

    // The development door (market/README.md): a second marketplace by its address, where the car's marketplace has the door.
    const auto add = [&](const QString& from) { return js("T.write('address', '" + from + "')") == "ok" && js("(document.activeElement.parentElement.querySelector('.go').click(), 1)") == "1"; };
    const auto had = shop.all();
    CHECK(js("T.go('Marketplace')") == "ok" && press("Sources") && js("document.querySelectorAll('input').length") == "0");
    shop.tell({{"source", QJsonObject{{"server", ""}, {"number", 0}, {"valid", false}}}});
    CHECK(core.ask("parked yes") == "ok" && anew() && view("plugins", "Marketplace") && press("Sources") && says("ivx.typing", "true") && says("T.body().startsWith('This car’s marketplace Official; every package is signed A second one, for testing Add')", "true"));
    CHECK(add("someone/else") && says("T.body().endsWith('An address begins with https://.')", "true") && shop.all() == had);  // no http(s) address: nothing is asked
    shop.refuse = {{"done", false}, {"said", "a second marketplace's address is https://, or http:// to an address of a private network"}};
    CHECK(add("http://203.0.113.7/market") && says("T.body().endsWith(`A second marketplace's address is https://, or http:// to an address of a private network.`)", "true") && shop.all() == had + "|source http://203.0.113.7/market");
    shop.refuse = {{"done", true}, {"said", "the second marketplace is https://lab.example/market: it is asked at the next refresh"}};
    CHECK(add(" https://lab.example/market ") && rig.wait([&] { return shop.all().endsWith("|source https://lab.example/market"); }));
    CHECK(says("T.body().includes('A second one, for testing https://lab.example/market Remove')", "true") && says("T.body().endsWith('it is asked at the next refresh.')", "true") && grab("sources-second"));
    shop.refuse = {{"done", true}, {"said", "the second marketplace is gone"}};
    CHECK(press("Remove") && rig.wait([&] { return shop.all().endsWith("|source https://lab.example/market|source "); }) && says("document.querySelectorAll('input').length", "1"));
    CHECK(core.ask("parked no") == "ok" && says("document.querySelector('input').disabled", "true"));
    std::puts("PASS NS-27 the development door: an http(s) address sets a second marketplace, which stands there with Remove; refused, it says why; without the door there is no field for one");

    // Opened again within three minutes: what the car has by now is shown without asking the marketplace; another address, set elsewhere, is asked at once.
    {
        QJsonValue before;
        {
            const std::lock_guard lock(shop.mutex);
            before = shop.now["plugins"];
        }
        const int since = shop.refreshed;
        CHECK(js("T.go('Marketplace')") == "ok" && js("T.go('Car')") == "ok" && js("!!T.tile('lately')") == "false");
        const int now = shop.refreshed;
        CHECK(now <= since + 1);
        shop.tell({{"valid", true}, {"plugins", QJsonArray{offer("lately", "1.0.0")}}});
        CHECK(js("T.go('Marketplace')") == "ok" && says("!!T.tile('lately')", "true") && shop.refreshed == now && js("T.go('Car')") == "ok");
        shop.tell({{"source", QJsonObject{{"server", "https://lab.example/other"}, {"number", 0}, {"valid", false}}}});
        CHECK(js("T.go('Updates')") == "ok" && rig.wait([&] { return shop.refreshed == now + 1; }));
        CHECK(says("T.head()", "Checked just now Check again") && js("T.go('Car')") == "ok" && js("T.go('Updates')") == "ok");
        pause(500);
        CHECK(shop.refreshed == now + 1);   // asked once, not at each opening
        shop.tell({{"source", QJsonObject{{"server", ""}, {"number", 0}, {"valid", false}}}, {"valid", false}, {"plugins", before}});
    }
    std::puts("PASS NS-39 opened again within three minutes, the Marketplace and Updates show what the car has by now, and ask another address at once");

    // On the screen and touched by nobody it draws nothing, asks for the plugins only when one of them changed, and needs no more memory: a full
    // collection once it has asked or drawn, every 30 s at the most (WebPages.cpp, bugs.md #16).
    const auto uses = [&] { return Rig::run("/bin/sh", {"-c", "grep RssAnon /proc/" + Rig::renderers().value(0) + "/status | tr -dc 0-9"}).second.toInt(); };
    CHECK(view("nina", "Sound bubble"));
    pause(1500);
    js("(globalThis.calls = [], (own => ivx.call = (what, given) => (calls.push(what + (given?.path ?? '')), own.call(ivx, what, given)))(ivx.call), globalThis.drawn = 0, new MutationObserver(all => drawn += all.length).observe(document.body, {subtree: true, childList: true, attributes: true, characterData: true}), 1)");
    pause(35000);
    const int levelled = uses();
    pause(60000);
    qInfo() << "kB, and a minute after:" << levelled << "->" << uses() << "asked in 95 s:" << js("calls.join()") << "drawn:" << js("drawn");
    CHECK(uses() < levelled + 600 && js("calls.filter(c => c === 'plugins').length").toInt() <= 5 && js("calls.filter(c => c.startsWith('page')).length") == "0" && js("drawn").toInt() <= 40);
    // The engine's collection is no page's: not on the window of ours, nor of a frame made empty by it, nor of a frame of another origin
    // (sandboxed: it says itself what it has; a frame from the network is refused here, by the engine's proxy).
    CHECK(js("typeof __ivxCollect + ' ' + typeof gc") == "undefined undefined");
    js("(globalThis.foreign = '', addEventListener('message', e => e.data?.held !== undefined && (foreign = e.data.held)), 1)");
    js("(f => { f.id = 'empty'; document.body.append(f); const g = document.createElement('iframe'); g.sandbox = 'allow-scripts'; g.srcdoc = '<script>parent.postMessage({held: typeof __ivxCollect + \\' \\' + typeof gc}, \\'*\\')</script>'; g.id = 'foreign'; document.body.append(g); return 1 })(document.createElement('iframe'))");
    CHECK(says("foreign", "undefined undefined"));
    qInfo() << "a frame made empty by the page has the collection:" << js("typeof document.getElementById('empty').contentWindow.__ivxCollect");  // the remainder revisor accepted, if it is there
    js("(document.getElementById('empty').remove(), document.getElementById('foreign').remove(), 1)");
    std::puts("PASS NS-13 the settings stand on the screen: nothing is drawn, nothing asked of her, the plugins twice a minute at most, and the memory levels off");

    // The car's software as UCM says it, asked of Nina (/api/software, IVX-PLT-UPD v0.1 §6). Her stand-in answers as she does from UCM, and the
    // test moves UCM (test_software). What is read: the words, and the button (off: pressed in vain).
    const QString soft = "(globalThis.said = () => T.body(), globalThis.go = () => T.buttons(),"
        " globalThis.ucm = more => __ninaTransport.call('', '/api/do', {action: 'test_software', ...more}), globalThis.reread = () => document.dispatchEvent(new Event('visibilitychange')),"
        " globalThis.reads = 0, globalThis.wasCall = __ninaTransport.call,"
        " __ninaTransport.call = (at, path, body, ...more) => (path === '/api/software' && body?.do === 'state' && ++reads, wasCall(at, path, body, ...more)), 1)";
    const auto still = [&] { const auto n = js("reads"); pause(3000); return js("reads") == n; };  // no more reads
    CHECK(view("system", "Software") && js(soft) == "1");
    CHECK(says("/^Software ivx-1.4.0, up to date Checked .*Check for update$/.test(said())", "true") && js("go()") == "Check for update" && still());
    std::puts("PASS NS-17 the car's software: up to date, as UCM says it, with Check for update; nothing asked again");

    CHECK(press("Check for update") && says("said()", "Asking for an update… Check Download Install Check for update") && js("go()") == "Check for update off");
    const auto first = js("reads").toInt();
    js("ucm({step: 'offered', offered: 'ivx-1.5.0'})");
    CHECK(says("said()", "ivx-1.5.0 is ready to install The car runs ivx-1.4.0 Check Download Install Update") && js("go()") == "Update" && js("reads").toInt() > first);
    CHECK(press("Update") && says("said()", "Downloading ivx-1.5.0… You can drive on. Check Download Install Update") && js("go()") == "Update off" && js("document.querySelector('.steps .is').textContent") == "Download" && grab("software-downloading"));
    js("ucm({step: 'installing', reason: 'waiting for the call to end'})");
    CHECK(says("said()", "Waits for the call to end Then ivx-1.5.0 goes in by itself. Check Download Install Update") && js("go()") == "Update off" && js("T.faults()") == "none");
    js("ucm({reason: 'waiting for the car to be parked'})");
    CHECK(says("said()", "Waits for the car to be parked Then ivx-1.5.0 goes in by itself. Check Download Install Update"));
    js("ucm({reason: ''})");
    CHECK(says("said()", "Installing ivx-1.5.0 Do not switch the car off. Check Download Install Update") && js("go()") == "Update off");
    js("ucm({step: 'done', runs: 'ivx-1.5.0', offered: ''})");
    CHECK(says("said()", "Updated to ivx-1.5.0 Check for update") && js("go()") == "Check for update" && still());
    std::puts("PASS NS-18 Check, then Update of what is offered: while a step is under way the button is off and it is asked every 2 s, then no more; while the car waits before it lays, it says for what");

    js("ucm({step: 'offered', offered: 'ivx-1.6.0', parked: 'false'})");
    js("reread()");
    CHECK(says("said().endsWith('Update Park the car to update')", "true") && js("go()") == "Update off" && js("T.press('Update')") == "off" && grab("software-park"));
    js("ucm({parked: '', refuse: 'the car is not parked'})");
    js("reread()");
    CHECK(says("go()", "Update") && !js("said()").contains("Park the car") && press("Update") && says("said().includes('The car is not parked.')", "true") && js("go()") == "Update");
    std::puts("PASS NS-19 not parked by her word: Update is off and says why; no word: UCM refuses, and its reason is shown as it is");

    js("ucm({refuse: '', parked: 'true', step: 'installing'})");
    CHECK(anew() && view("system", "Software") && js(soft) == "1" && says("said().startsWith('Installing ivx-1.6.0')", "true") && js("go()") == "Update off");
    js("ucm({step: 'failed', runs: 'ivx-1.5.0', reason: 'the bundle did not verify'})");
    CHECK(says("said()", "The update did not go in The bundle did not verify. The car runs ivx-1.5.0. Check for update") && js("go()") == "Check for update" && still());
    std::puts("PASS NS-20 the page is loaded again in the middle of an install: it reads the state anew and follows it to its end");

    js("ucm({silent: true})");
    js("reread()");
    CHECK(says("said()", "The update service does not answer.") && js("go()") == "");
    js("ucm({step: 'no_server', reason: 'no route to the server'})");
    js("reread()");
    CHECK(says("said()", "The update server cannot be reached No route to the server. Check for update") && js("go()") == "Check for update");
    std::puts("PASS NS-21 UCM silent: that is said; the server unreachable: UCM's words");

    js("ucm({step: 'unknown', runs: 'ivx-1.5.0', reason: ''})");
    js("reread()");
    CHECK(says("/^Software ivx-1.5.0 Checked .*Check for update$/.test(said()) && !said().includes('up to date')", "true"));
    std::puts("PASS NS-22 the step not known: the software that runs and when it was checked, and nothing said of being up to date");

    js("ucm({valid: 'false', reason: 'this car is updated at its workshop'})");
    js("reread()");
    CHECK(says("said()", "No update is started from here This car is updated at its workshop.") && js("go()") == "");
    js("ucm({valid: 'true', step: 'up_to_date'})");
    js("reread()");
    CHECK(says("said().startsWith('Software ivx-1.5.0, up to date')", "true") && js("go()") == "Check for update");
    std::puts("PASS NS-23 a car with no update a person starts (valid false): UCM's reason and no button; valid again, as before");

    // Appearance: Auto, Light or Dark. It sends, Nina keeps it (her stand-in here) and tells the System UI; her word is lit, and what the screen
    // shows now is the page's ivx.mode.
    CHECK(view("system", "Appearance") && says("T.lit()", "Auto") && js("T.body()") == "Auto Light Dark Now: dark Light from sunrise to sunset where the car is, dark at night.");
    CHECK(press("Light") && says("T.lit()", "Light") && js("T.body()") == "Auto Light Dark Now: dark Stays light until you choose Auto again.");  // what is shown is the System UI's to say
    js("T.ask('/api/appearance', {do: 'state'})");
    CHECK(says("answer?.choice", "light") && core.ask("mode day") == "ok" && says("T.body().includes('Now: light')", "true"));
    CHECK(anew() && view("system", "Appearance") && says("T.lit()", "Light"));
    CHECK(press("Dark") && says("T.lit()", "Dark") && core.ask("mode night") == "ok" && says("T.body().includes('Now: dark')", "true") && press("Auto") && says("T.lit()", "Auto"));
    std::puts("PASS NS-25 Appearance: Auto, Light and Dark are sent to Nina and her word is lit; it is hers after the page begins again; the screen's mode is the page's");
    js("T.ask('/api/do', {action: 'test_appearance', missing: true})");
    CHECK(says("answer?.ok", "true") && press("Light") && says("T.body().endsWith('Not in a car.')", "true") && js("T.lit()") == "Auto");
    CHECK(anew() && core.ask("view settings system") == "ok" && says("T.subjects()", "Software"));
    std::puts("PASS NS-26 a Nina that has no Appearance: it says what she answers and lights nothing that she did not keep; begun anew, there is no such subject");

    // The switch on the page, with IVI Core and the installer: it stands as it will be while that is under way; refused at the end, it is back with the reason.
    CHECK(view("plugins", "Skills") && says("!!T.tile('counter')", "true") && js("(T.tile('counter').querySelector('.open').click(), 1)") == "1" && says("T.switched()", "true"));
    CHECK(press("Counter") && rig.wait([&] { return shop.all().endsWith("off counter"); }, 5000) && says("T.switched() + T.buttons().includes('Counter off')", "falsetrue"));
    shop.did(false, "only while the car is parked");
    CHECK(says("T.switched() + T.body().includes('Only while the car is parked.') + T.buttons().includes('Counter off')", "truetruefalse"));
    // A refusal at once.
    shop.refuse = {{"done", false}, {"said", "another change of the plugins is at work"}};
    CHECK(press("Counter") && says("T.body().includes('Another change of the plugins is at work.')", "true") && js("T.switched()") == "true");

    // plugins/common/CarPluginsCard.h, plugin_switch: what the page asks reaches ivx-plugind, and what is off is told so.
    const auto page = [&](const QString& what) { return rig.core->ask("page settings " + QString(what).replace('\n', QChar(0x2028))); };  // the IVI Core of now: it is started again below
    const auto call = [&](const char* what, const char* with, const char* take) {
        page(QString("(globalThis.got = '', globalThis.ivx.call('%1', %2).then(a => got = String((a => %3)(a)), () => got = 'nobody'), 1)").arg(what, with, take));
        return rig.wait([&] { return !page("got").isEmpty(); }, 5000) ? page("got") : QString("slow");
    };
    const char* off = "(p => p.off + ' ' + p.state)(a.plugins.find(p => p.name === 'counter'))";
    CHECK(call("plugins", "{}", off).startsWith("false "));
    const auto before = shop.all();
    CHECK(call("plugin_switch", "{name: 'counter', on: false}", "a.done") == "true" && shop.all() == before + "|off counter");
    shop.did(true, "counter is switched off");
    CHECK(call("market", "{}", "[a.last.what, a.last.name, a.last.done, a.last.said].join()") == "off,counter,true,counter is switched off");
    shop.refuse = {{"done", false}, {"said", "another change of the plugins is at work"}};
    CHECK(call("plugin_switch", "{name: 'counter', on: true}", "a.done + ' ' + a.said") == "false another change of the plugins is at work" && shop.all() == before + "|off counter|on counter");
    CHECK(call("plugin_switch", "{name: 'counter'}", "a.done + ' ' + a.said") == "false on or off?" && shop.all() == before + "|off counter|on counter");
    CHECK(write(rig.root + "/switched-off", "counter\n") && rig.startCore() && rig.show(mine, "settings"));
    CHECK(rig.wait([&] { return call("plugins", "{}", off) == "true off"; }, 15000));
    CHECK(rig.core->ask("view settings plugins") == "ok" && rig.wait([&] { return page(Tools) == "ok"; }, 15000));
    CHECK(rig.wait([&] { return page("T.go('Skills') + T.told('counter').startsWith('Off|')") == "oktrue"; }, 15000) && page("(T.tile('counter').querySelector('.open').click(), T.switched())") == "false" && page("T.buttons().includes('Test')") == "false");
    std::puts("PASS NS-38 plugin_switch {name, on} is asked of the installer and its refusal told; one that is off has `off`");
    CHECK(rig.supervisor->end());
    return 0;
}
