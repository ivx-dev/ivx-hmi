// Nina Live's own settings page in the car, not a byte of it changed, over a node that stands in for hers. All else is real:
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
    CHECK(core.ask("size settings 1280 340") == "ok");
    const QString card = "document.querySelector('nina-settings-card')?.shadowRoot?.querySelector('%1')";
    const auto part = [&](const char* name, const char* of) { return card.arg(name) + "?." + of; };
    const QString shown = "[...document.querySelector('section.page.on').children].filter(c => c.checkVisibility()).map(c => c.localName.slice(5, -5) + (c.dataset.plugin ? ':' + c.dataset.plugin : '')).join()";
    CHECK(says(part(".persona", "options.length"), "2") && js(part(".dndw", "checked")) == "false");
    CHECK(says(shown, "plugins,persona,settings,bubble"));
    // One that comes later has its card then: Live makes it as the page begins, so the page begins again.
    CHECK(rig.show(rig.plugin("counter"), "full") && core.ask("hide counter") == "ok");
    CHECK(says(shown, "plugins,persona,settings,bubble,plugin-settings:counter"));
    CHECK(says(part(".persona", "options.length"), "2"));
    CHECK(js("location.pathname + location.search") == "/live/side.html?page=settings" && js("document.querySelector('nav').checkVisibility()") == "false");
    CHECK(js("document.querySelector('section.page.on').children.length") == "9");  // Live has made its own too; they are not shown
    CHECK(js("innerWidth + ' ' + innerHeight") == "1280 340" && js("(p => p.scrollHeight > p.clientHeight && getComputedStyle(p).overflowY)(document.querySelector('section.page.on'))") == "auto");
    CHECK(js("Object.keys(__ninaStreams).length") == "1" && js("__ninaStreams[location.origin] === __ninaTransport.stream()") == "true");
    CHECK(says(card.arg(".bg img") + "?.naturalWidth > 0", "true") && js(card.arg(".icon ha-icon") + "?.querySelector('svg') !== null") == "true");
    rig.wait([] { return false; }, 2500);  // its picture comes up
    CHECK(core.ask("grab settings nina-settings") == "ok");
    std::puts("PASS NS-01 Live's own page, its cards in Live's order; its tabs and a host's cards are not shown");

    // A finger scrolls the page itself, and presses nothing.
    js("(globalThis.page = document.querySelector('section.page.on'), globalThis.clicked = 0, addEventListener('click', () => ++clicked, true), 1)");
    CHECK(core.ask("drag settings page 0 -150 600 250") == "ok" && says("page.scrollTop > 100 && page.scrollTop < 200", "true") && js("clicked") == "0");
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
    CHECK(js("told('settings')") == "built in|Nina's own settings \u00b7 0.1.0" && js("told('recipes').startsWith('installed|')") == "true");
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
    const auto uses = [&] { return Rig::run("/bin/sh", {"-c", "grep RssAnon /proc/" + Rig::renderers().value(0) + "/status | tr -dc 0-9"}).second.toInt() / 1024; };
    // How far out the waves are, along the axis to the right of her, in pixels of the canvas: the places where something is drawn.
    const QString out = "((c, e) => { const s = c.width / 5, y = Math.round(e.getAttribute('cy') * s), row = c.getContext('2d').getImageData(0, y, c.width, 1).data, at = [];"
                        " for (let x = Math.ceil(e.getAttribute('cx') * s); x < c.width; x++) if (row[4 * x + 3] && !row[4 * x - 1]) at.push(x); return at.join() })(" + plan + ".querySelector('canvas'), " + plan + ".querySelector('.edge'))";
    js("(globalThis.asked = 0, (own => ivx.call = (what, given) => (asked += what === 'plugins', own.call(ivx, what, given)))(ivx.call), 1)");
    const int before = uses();
    const auto then = js(out);
    rig.wait([] { return false; }, 10000);
    const auto now = js(out);
    qInfo() << "MiB in ten seconds:" << before << "->" << uses() << "waves at:" << then << now << "asked:" << js("asked");
    CHECK(uses() < before + 3 && rig.wait([&] { return js(out) != now; }, 1000) && now.split(',').size() >= 2 && js("asked").toInt() <= 1);
    CHECK(js(plan + ".querySelectorAll('animate').length") == "0");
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
    CHECK(rig.supervisor->end());
    return 0;
}
