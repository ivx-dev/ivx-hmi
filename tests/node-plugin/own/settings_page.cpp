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
    CHECK(says("shown('models', '.m', '.save', '.think', '.refresh')", "1100") && js("shown('plugins', '.pl', '.plugsw', '.pl button', '.from', '.refresh')") == "11000");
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
    CHECK(drag(-100, "60 " + QString::number(at() + 200)));  // so that what is under the drawing is in sight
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
    CHECK(rig.supervisor->end());
    return 0;
}
