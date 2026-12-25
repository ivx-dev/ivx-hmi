// Nina's settings as a page of Nina Live's: her card, unchanged, over a node that stands in for hers. All else is real:
// Theia, IVI Core, the engine.
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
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
    const QString card = "document.querySelector('nina-settings-card')?.shadowRoot?.querySelector('%1')";
    const auto part = [&](const char* name, const char* of) { return card.arg(name) + "?." + of; };
    CHECK(says(part(".persona", "options.length"), "2") && js(part(".dndw", "checked")) == "false" && js(part(".msg", "textContent")) == "");
    CHECK(js("__ninaTransport.stream().constructor.name") == "EventTarget" && js(part(".greetw", "checked")) == "false");
    CHECK(says(card.arg(".bg img") + "?.naturalWidth > 0", "true") && js(card.arg(".icon ha-icon") + "?.querySelector('svg') !== null") == "true");
    CHECK(says("document.querySelector('nina-persona-card').shadowRoot.querySelector('.who').value", "nina"));
    CHECK(says("innerHeight === Math.ceil(document.body.getBoundingClientRect().height) && innerHeight > 300", "true"));
    rig.wait([] { return false; }, 2500);  // its picture comes up
    CHECK(core.ask("grab settings nina-settings") == "ok");
    std::puts("PASS NS-01 Live's card is drawn, from her state");

    js("(globalThis.shown = (card, ...parts) => parts.map(p => +!!document.querySelector(`nina-${card}-card`)?.shadowRoot.querySelector(p)?.checkVisibility()).join(''), 1)");
    CHECK(js("[...document.querySelector('main').children].map(c => c.localName.split('-')[1]).join()") == "plugins,persona,settings,bubble,models");
    CHECK(js("shown('settings', '.persona', '.dndw', '.dndadd', '.greetw', '.save', '.w0', '.adv', '.reset')") == "11111000");
    CHECK(js("shown('persona', '.who', '.pvoice', '.hold')") == "110" && js("shown('bubble', '.plan', '.hear', '.plus', '.d', '.reset')") == "11000");
    CHECK(says("shown('models', '.m', '.save', '.think', '.refresh')", "1100") && js("shown('plugins', '.br', '.pl', '.from', '.refresh', 'h4:has(+ .mks)')") == "10000");
    CHECK(js("(r => r.height > 180 && r.height < 200 && r.width < 400)(document.querySelector('nina-bubble-card').shadowRoot.querySelector('.plan').getBoundingClientRect())") == "true");
    // Live's words, word for word; the car's dials after Live's note, not in its place.
    const QString of = "document.querySelector('nina-%1-card').shadowRoot.querySelector('%2').textContent";
    CHECK(js(of.arg("settings", ".sub")) == "her look and her temperament" && js(of.arg("bubble", ".sub")) == "how far her voice and the music carry");
    CHECK(js(of.arg("bubble", ".content > .note:nth-last-child(2)")).startsWith("Drag the bubble's edge, or − and +: her voice and the music carry to it.")
          && js(of.arg("bubble", ".content > .note:last-child")).startsWith("The dials: left, where you sit"));
    std::puts("PASS NS-06 five cards in Live's order and Live's words, and of each what she says that she does");

    // What a list is chosen from is in the page: the engine's own is not in the window's picture.
    const auto middle = [&](const QString& of) {
        const auto at = js("(r => [r.x + r.width / 2, r.y + r.height / 2].join(' '))(" + of + ".getBoundingClientRect())");
        const bool ok = core.ask("touch settings " + at) == "ok";
        rig.wait([] { return false; }, 700);
        return ok;
    };
    const QString voice = "document.querySelector('nina-persona-card').shadowRoot.querySelector('.pvoice')", list = "document.querySelector('ivx-choice')";
    js("(__ninaTransport.stream().dispatchEvent(new MessageEvent('ev', {data: JSON.stringify({ev: 'personas', active: 'nina', voices: ['Kore', 'Leda'], list: [{name: 'nina', said: 'Nina', voice: 'Aoede', moods: []}]})})),"
       " globalThis.changed = '', " + voice + ".addEventListener('change', e => changed = e.target.value), 1)");
    CHECK(says(voice + ".options.length", "3") && middle(voice));
    CHECK(js(list + "?.shadowRoot.querySelectorAll('button').length") == "3" && core.ask("grab settings nina-choice") == "ok");
    CHECK(middle(list + ".shadowRoot.querySelectorAll('button')[1]") && js("changed + ' ' + (" + list + " === null) + ' ' + " + voice + ".value") == "Kore true Kore");
    CHECK(middle(voice) && js(list + " !== null") == "true" && core.ask("touch settings 5 5") == "ok" && says(list + " === null", "true") && js("changed") == "Kore");
    std::puts("PASS NS-08 a list opens under the finger, in the page, and one of it is taken; a touch beside it takes none");

    // The one Plugins card: what Nina says of herself and, from IVI Core, the plugins of the car, in Live's rows.
    js("(globalThis.plugs = document.querySelector('nina-plugins-card').shadowRoot, globalThis.row = name => [...plugs.querySelectorAll('.pl')].find(r => r.querySelector('b').textContent === name),"
       " globalThis.told = name => (r => r && [...r.querySelectorAll('.pill, .what > div, button, .plugsw')].map(e => e.textContent || 'switch').join('|'))(row(name)), 1)");
    CHECK(js("document.querySelectorAll('nina-plugins-card').length") == "1");
    CHECK(says("[...plugs.querySelectorAll('.br > summary')].map(s => s.innerText.replace(/\\s+/g, ' ').trim()).join('|')", "Skills what she knows to do 1 of 1 in use|Other no category given 1 of 1 in use"));
    CHECK(says("told('settings')", "installed|ready|Nina's own settings|settings · 0.1.0"));
    js("(plugs.querySelectorAll('.br > summary').forEach(s => s.click()), 1)");
    CHECK(says("[...plugs.querySelectorAll('.pl')].map(r => +r.checkVisibility()).join('')", "11"));
    rig.wait([] { return false; }, 300);
    CHECK(core.ask("grab settings nina-plugins") == "ok");
    js("(globalThis.real = ivx.call.bind(ivx), globalThis.asked = [], globalThis.one = more => ({name: 'feeds', version: '0.2.0', category: 'services/information', about: 'news', state: 'ready', why: '', process: true, settings: true, ...more}),"
       " globalThis.cars = [one()], ivx.call = (what, given) => what === 'plugins' ? Promise.resolve({plugins: cars}) : what.startsWith('plugin_') ? (asked.push(what + ' ' + given.name), Promise.resolve({done: given.name === 'feeds'})) : real(what, given), 1)");
    CHECK(says("told('feeds')", "installed|ready|news|feeds · 0.2.0|Configure|Restart") && js("told('settings') === undefined") == "true");
    js("([...row('feeds').querySelectorAll('button')].forEach(b => b.click()), 1)");
    CHECK(says("asked.join()", "plugin_configure feeds,plugin_restart feeds") && says("plugs.querySelector('.msg').textContent", ""));
    CHECK(says("told('feeds')", "installed|restarting|news|feeds · 0.2.0|Configure") && says("told('feeds')", "installed|ready|news|feeds · 0.2.0|Configure|Restart"));
    js("(cars = [one({state: 'stopped', why: 'It failed 4 times.', settings: false})], 1)");
    CHECK(says("told('feeds')", "installed|stopped|news|feeds · 0.2.0|It failed 4 times.|Restart") && says("plugs.querySelector('.tally').textContent", "1 of 1 in use · 1 not running"));
    js("(cars = [one({state: 'Nina does not take it', why: 'Made for a <b>newer</b> Nina.', process: false})], 1)");
    CHECK(says("told('feeds')", "installed|Nina does not take it|news|feeds · 0.2.0|Made for a <b>newer</b> Nina.|Configure") && js("plugs.querySelector('.tally').textContent") == "1 of 1 in use");
    js("(cars = [one({state: 'off'})], 1)");
    CHECK(says("plugs.querySelector('.tally').textContent", "0 of 1 in use"));
    js("(ivx.call = real, 1)");
    CHECK(says("told('settings')", "installed|ready|Nina's own settings|settings · 0.1.0"));
    std::puts("PASS NS-11 one Plugins card, Live's: the car's plugins in its rows and branches, with Configure and Restart, and no button for what cannot be done");

    // As high as its cards, in a page of the shell's: a finger on a card scrolls that, and presses nothing.
    CHECK(core.ask("within settings 300") == "ok");
    const auto place = [&](const QString& of) { return js("(r => [r.x + r.width / 2, r.y + r.height / 2].join(' '))(" + of + ".getBoundingClientRect())"); };
    const auto at = [&] { return core.ask("scrolled settings").toInt(); };
    const auto pull = [&](int by, const QString& of) { return core.ask("drag settings page 0 " + QString::number(by) + " " + place(of)) == "ok"; };
    CHECK(at() == 0 && pull(-150, "document.querySelector('nina-plugins-card')") && rig.wait([&] { return at() > 100; }, 2000));
    const int far = at();
    js("(globalThis.clicked = 0, addEventListener('click', () => ++clicked, true), 1)");
    rig.wait([] { return false; }, 500);
    CHECK(at() == far && far < 200);  // it rested before it was let go
    const QString plan = "document.querySelector('nina-bubble-card').shadowRoot.querySelector('.plan')";
    for (int i = 0; i < 12 && js(plan + ".getBoundingClientRect().bottom").toDouble() > at() + 290; ++i)
        CHECK(core.ask("drag settings page 0 -120 60 " + QString::number(at() + 200)) == "ok");
    const int there = at();
    CHECK(there > far && js(plan + ".getBoundingClientRect().bottom").toDouble() <= there + 300 && js("clicked") == "0");
    // The drawing's: from its edge, right of her. Not from beside that, nor across the drawing from above it.
    const QString drawn = "document.querySelector('nina-bubble-card').shadowRoot.querySelector('.edge').getAttribute('r')";
    const auto on = [&](double right, double down) {  // metres from her
        return js("((plan, m) => [m.e + (.25 + " + QString::number(right) + ") * m.a, m.f + (.9 + " + QString::number(down) + ") * m.a].join(' '))(" + plan + ", " + plan + ".getScreenCTM())");
    };
    const auto wide = js(drawn);
    CHECK(wide.toDouble() > 0.5 && wide.toDouble() < 2);
    const auto drag = [&](int by, const QString& from) { return core.ask("drag settings page 0 " + QString::number(by) + " " + from) == "ok"; };
    // Watched: let go, the card asks what she kept, and this test's Nina keeps nothing.
    js("(globalThis.widths = [], new MutationObserver(() => widths.push(" + drawn + ")).observe(document.querySelector('nina-bubble-card').shadowRoot.querySelector('.edge'), {attributes: true}), 1)");
    const auto moved = [&] { return js("widths.some(r => r !== '" + wide + "')") == "true"; };
    const bool dragged = drag(-60, on(wide.toDouble() * 0.96, wide.toDouble() * 0.28));
    CHECK(dragged && at() == there && moved());
    CHECK(core.ask("drag settings page 0 100 60 " + QString::number(there + 150)) == "ok" && rig.wait([&] { return at() < there - 60; }, 2000) && js("clicked") == "0");
    CHECK(rig.wait([&] { return js(drawn) == wide; }, 3000));  // as she has it again
    js("(widths.length = 0, 1)");
    const auto now = wide;
    const int back = at();
    CHECK(drag(60, on(2.2, now.toDouble() < 1.6 ? 0 : -0.8)) && rig.wait([&] { return at() < back - 30; }, 2000) && !moved());
    for (int i = 0; i < 4 && js(plan + ".getBoundingClientRect().bottom").toDouble() > at() + 270; ++i)  // what is under the drawing is in sight
        CHECK(drag(-100, "60 " + QString::number(at() + 200)));
    const int up = at();
    CHECK(drag(-200, js("(r => [r.x + r.width / 2, r.bottom + 12].join(' '))(" + plan + ".getBoundingClientRect())")) && rig.wait([&] { return at() > up + 60; }, 2000) && !moved());
    std::puts("PASS NS-09 a finger on her cards scrolls the settings and presses nothing; on the bubble's edge it is the bubble's, across the drawing not");

    js("(" + part(".dndw", "click()") + ", 1)");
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

    // An event is missed: the page is told to read again, and draws anew.
    js("(document.querySelector('nina-settings-card').old = true, 1)");
    CHECK(says(part(".greetw", "checked"), "true"));
    ask("missed", "/api/do", "{action: 'test_miss'}");
    CHECK(says("document.querySelector('nina-settings-card')?.old", "undefined") && says(part(".dndw", "checked"), "true"));
    std::puts("PASS NS-04 an event is missed: all is read again");

    CHECK(rig.kill(mine) && says(part(".dndw", "checked"), "false") && says("ivx.available", "true"));
    js("(" + part(".greetw", "click()") + ", 1)");
    CHECK(says("heard.at(-1).greet", "true"));
    std::puts("PASS NS-05 her process is killed: the page has the new one's state, and hears it");

    js("(globalThis.before = __ninaTransport.call, __ninaTransport.call = async (...a) => { const s = await before(...a); delete s.does; return s }, __ninaTransport.stream().dispatchEvent(new Event('up')), 1)");
    CHECK(says("[...document.querySelector('main').children].map(c => c.localName.split('-')[1]).join()", "plugins,settings,models") && js("shown('models', '.ml', '.where', '.save', '.think', '.refresh')") == "10000");
    CHECK(js("shown('settings', '.persona', '.dndw', '.dndadd', '.greetw', '.save', '.w0')") == "011000");
    std::puts("PASS NS-07 a Nina that does not say what she does: do not disturb, as before");
    // Her models are a card only where she has a task runner: else Live's one line, "no task runner", is not shown.
    js("(__ninaTransport.call = async (...a) => { const s = await before(...a); if (s?.facts?.settings) delete s.facts.settings.task_models; return s }, __ninaTransport.stream().dispatchEvent(new Event('up')), 1)");
    CHECK(says("[...document.querySelector('main').children].map(c => c.localName.split('-')[1]).join()", "plugins,persona,settings,bubble"));
    std::puts("PASS NS-10 without a task runner there is no card of her models");

    // Seen in part, scrolled in Home's column: a long list is whole in that part, and its last choice is there for a finger.
    js("(globalThis.many = names => __ninaTransport.stream().dispatchEvent(new MessageEvent('ev', {data: JSON.stringify({ev: 'personas', active: 'nina', voices: names, list: [{name: 'nina', said: 'Nina', voice: 'Aoede', moods: []}]})})),"
       " many([...Array(12)].map((_, i) => 'Voice ' + i)), 1)");
    CHECK(says(voice + ".options.length", "13"));
    for (const int below : {255, 150, 5}) {  // so far down in what is seen
        const int field = js("Math.round(" + voice + ".getBoundingClientRect().top)").toInt();
        CHECK(core.ask("scroll settings " + QString::number(field - below)) == "ok");
        rig.wait([] { return false; }, 500);
        const int from = core.ask("scrolled settings").toInt();
        CHECK(from == field - below);
        js("(globalThis.taken = '', " + voice + ".addEventListener('change', e => taken = e.target.value, {once: true}), 1)");
        CHECK(middle(voice) && says(list + " !== null", "true"));
        const QString box = js("(r => [Math.round(r.top), Math.round(r.bottom)].join())(" + list + ".shadowRoot.querySelector('div').getBoundingClientRect())");
        qInfo() << "seen from" << from << "the list" << box;
        CHECK(box.section(',', 0, 0).toInt() >= from && box.section(',', 1).toInt() <= from + 300);
        js("(" + list + ".shadowRoot.querySelector('div').scrollTop = 9999, 1)");
        const QString last = list + ".shadowRoot.querySelector('button:last-child')";
        CHECK(js("Math.round(" + last + ".getBoundingClientRect().bottom) <= " + QString::number(from + 300)) == "true" && middle(last) && says("taken", "Voice 11"));
        js("(" + voice + ".value = '', 1)");
    }
    std::puts("PASS NS-12 a long list stands in the part of the page that is seen, and its last choice is taken");

    // On the screen and touched by nobody it needs no more memory: 17 MiB in ten seconds, while its waves were drawn 60 times each.
    const auto uses = [&] { return Rig::run("/bin/sh", {"-c", "grep RssAnon /proc/" + Rig::renderers().value(0) + "/status | tr -dc 0-9"}).second.toInt() / 1024; };
    const QString wave = "document.querySelector('nina-bubble-card').shadowRoot.querySelector('.ripple').r.animVal.value";
    const int before = uses();
    const auto then = js(wave);
    rig.wait([] { return false; }, 10000);
    qInfo() << "MiB in ten seconds:" << before << "->" << uses() << "a wave:" << then << js(wave);
    CHECK(uses() < before + 8 && js(wave) != then);
    std::puts("PASS NS-13 the settings stand on the screen: the waves about her move, and the memory stays");
    CHECK(rig.supervisor->end());
    return 0;
}
