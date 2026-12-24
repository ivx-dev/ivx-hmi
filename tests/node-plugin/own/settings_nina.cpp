// Nina's settings as Live's card with her own node, all real but her language model (scripts/with-nina settings).
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    CHECK(rig.withNina());
    auto& mine = rig.plugin("settings");
    CHECK(rig.start() && !Rig::pid(mine) && rig.show(mine, "settings"));
    if (rig.driven()) return 0;
    const auto js = [&](const QString& what) { return rig.core->ask("page settings " + what); };
    const auto says = [&](const QString& what, const QString& want) {
        const bool so = Rig::wait([&] { return js(what) == want; }, 20000);
        if (!so) qCritical() << what << js(what);
        return so;
    };
    const auto part = [](const char* name, const char* of) {
        return QString("document.querySelector('nina-settings-card')?.shadowRoot?.querySelector('%1')?.%2").arg(name, of);
    };
    CHECK(says(part(".dndw", "checked"), "false"));
    js("(globalThis.state = null, __ninaTransport.call('', '/api/state').then(s => state = s, e => state = String(e)), 1)");
    CHECK(says("state !== null", "true"));
    std::printf("her state: %s\n", qPrintable(js("JSON.stringify(state)")));
    Rig::wait([] { return false; }, 2500);  // its picture comes up
    rig.core->ask("grab settings nina-settings-real");  // with TEST_UNDECLARED_OUTPUTS_DIR
    CHECK(js("[...document.querySelector('main').children].map(c => c.localName.split('-')[1]).join()") == "plugins,persona,settings,bubble");  // her car core has no task runner: no card of her models
    CHECK(says("document.querySelector('nina-plugins-card').shadowRoot.querySelectorAll('.pl').length", "1"));
    CHECK(js("[...document.querySelector('nina-plugins-card').shadowRoot.querySelectorAll('button, input, select')].filter(at => at.checkVisibility()).length") == "0");
    js("(document.querySelector('nina-plugins-card').shadowRoot.querySelectorAll('details').forEach(at => at.open = true), 1)");
    CHECK(js("[...document.querySelector('nina-plugins-card').shadowRoot.querySelectorAll('button, input, select')].filter(at => at.checkVisibility()).length") == "0");
    rig.core->ask("grab settings nina-plugins-real");
    std::puts("PASS HS-01 her own node answers, and Live's card is drawn from her state");

    js("(globalThis.heard = [], __ninaTransport.stream().addEventListener('ev', m => heard.push(JSON.parse(m.data))), 1)");
    js("(" + part(".dndw", "click()") + ", 1)");
    CHECK(says("heard.some(e => e.ev === 'settings' && e.dnd?.on === true)", "true") && says(part(".dndnow", "textContent"), "on now") && js(part(".dndmsg", "textContent")) == "");
    js("(" + part(".dndadd", "click()") + ", 1)");
    CHECK(says(part(".dndspans .from", "value"), "22:00") && says(part(".dndmsg", "textContent"), "saved"));
    std::puts("PASS HS-02 do not disturb is switched on, and a time is added: she keeps both and tells it");

    const auto refused = [&](const char* path, const char* body) {
        js(QString("(globalThis.got = null, __ninaTransport.call('', '%1', %2).then(r => got = r, e => got = {gone: 1}), 1)").arg(path, body));
        const bool so = Rig::wait([&] { return js("typeof got?.error") == "string"; });
        std::printf("%s %s: %s\n", path, body, qPrintable(js("JSON.stringify(got)")));
        return so;
    };
    CHECK(refused("/api/do", "{action: 'temperament', arg: '{}'}") && refused("/api/do", "{action: 'play', arg: ''}") && refused("/api/guest", "{}"));
    std::puts("PASS HS-03 what a car's settings do not have is refused with a word");
    // The sound bubble, as she keeps it: by a button, by a drag of its edge, and the point that the person saves.
    const auto of = [](const char* name) { return QString("document.querySelector('nina-bubble-card').shadowRoot.querySelector('%1')").arg(name); };
    const auto metres = [&](const char* want) { return says(of(".r") + ".textContent.split(' ')[0]", want); };
    CHECK(metres("1.0"));  // nina-car-try's file has none: her dialogue's own. A car starts at 2 (car.yaml)
    js("(" + of(".plus") + ".click(), 1)");
    CHECK(metres("1.4"));
    js("((plan, at) => { const r = plan.getBoundingClientRect(), k = r.width / 2.7, e = far => ({pointerId: 1, clientX: r.x + (.1 + .25 + .8 * far) * k, clientY: r.y + r.height / 2 - .6 * far * k});"
       " plan.setPointerCapture = () => {}; plan.dispatchEvent(new PointerEvent('pointerdown', e(1.4))); plan.dispatchEvent(new PointerEvent('pointermove', e(1))); plan.dispatchEvent(new PointerEvent('pointerup', e(1))) })(" + of(".plan") + ")");
    CHECK(metres("1.0"));
    js("(" + of(".d") + ".value = '1.2', " + of(".here") + ".click(), 1)");
    CHECK(metres("1.2") && says(of(".pts") + ".children.length", "1"));
    js("(" + of(".reset") + ".click(), 1)");
    CHECK(metres("1.0") && says(of(".pts") + ".children.length", "0"));
    std::puts("PASS HS-04 the sound bubble: she keeps what a button, a drag and Save make of it");

    // Its two values by the two dials, as the System UI tells of them.
    const auto dial = [&](const char* which, int by) { js(QString("(ivx.turned({dial: '%1', by: %2}), 1)").arg(which).arg(by)); };
    const auto where = [&](const char* want) { return says(of(".d") + ".value", want); };
    const QString held = "document.querySelector('nina-bubble-card').shadowRoot.querySelector('.dials').classList.contains('held')";
    CHECK(where("1.0") && says(of(".who") + ".cx.baseVal.value.toFixed(2)", "1.25"));
    dial("in", 0);
    for (int i = 0; i < 9 && js("document.querySelector('main').children[" + QString::number(i) + "].localName") != "nina-bubble-card"; ++i) dial("right", 1);
    CHECK(js(held) == "false");
    dial("left", 0);
    CHECK(says(held, "true"));
    for (int i = 0; i < 4; ++i) dial("right", 1);
    CHECK(metres("1.4") && where("1.0"));
    for (int i = 0; i < 2; ++i) dial("left", -1);
    CHECK(where("0.8") && metres("1.4"));
    QTest::qWait(1500);  // she has it
    dial("left", 0);
    CHECK(metres("0.8") && says(of(".pts") + ".children.length", "1") && says(of(".r") + ".textContent.includes('+2.9 dB')", "true"));
    dial("right", 0);
    CHECK(says(held, "false"));
    std::puts("PASS HS-05 the left dial is where the person sits, the right one how far she carries, pressed they are saved: as loud as before, there");
    js("((plan, at) => { const r = plan.getBoundingClientRect(), k = r.width / 2.7, e = x => ({bubbles: true, composed: true, pointerId: 1, clientX: r.x + (.1 + .25 + x) * k, clientY: r.y + r.height / 2});"
       " plan.setPointerCapture = () => {}; plan.dispatchEvent(new PointerEvent('pointerdown', e(.8))); plan.dispatchEvent(new PointerEvent('pointermove', e(1.5))); plan.dispatchEvent(new PointerEvent('pointerup', e(1.5))) })(" + of(".plan") + ")");
    CHECK(where("1.5") && metres("0.8") && js(held) == "true");
    js("(" + of(".reset") + ".click(), 1)");
    CHECK(metres("1.0"));
    std::puts("PASS HS-06 the dot is dragged and the bubble stays; a touched card has the dials");
    CHECK(rig.supervisor->end());
    return 0;
}
