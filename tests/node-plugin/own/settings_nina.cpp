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
    std::printf("the cards: %s\n", qPrintable(js("[...document.querySelector('section.page.on').children].filter(c => c.checkVisibility()).map(c => c.localName.slice(5, -5)).join()")));
    CHECK(says("[...document.querySelector('section.page.on').children].filter(c => c.checkVisibility()).map(c => c.localName.slice(5, -5)).join().startsWith('plugins,persona,settings,bubble')", "true"));
    const QString plugs = "document.querySelector('nina-plugins-card').shadowRoot.querySelector";
    CHECK(says("[..." + plugs + "All('.pl b')].some(b => b.textContent === 'settings')", "true"));
    std::printf("the rows: %s\n", qPrintable(js("[..." + plugs + "All('.pl')].map(r => r.innerText.replace(/\\s+/g, ' ')).join(' | ')")));
    js("(" + plugs + "All('details').forEach(at => at.open = true), 1)");
    js("(" + plugs + "('.refresh').click(), 1)");
    CHECK(says(plugs + "('.msg').textContent", "not in the car yet (plugin_market_update)"));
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
    js("((plan) => { const m = plan.getScreenCTM(), e = far => ({pointerId: 1, clientX: m.e + (.25 + far) * m.a, clientY: m.f + 1.75 * m.d});"
       " plan.setPointerCapture = () => {}; plan.dispatchEvent(new PointerEvent('pointerdown', e(1.4))); plan.dispatchEvent(new PointerEvent('pointermove', e(1))); plan.dispatchEvent(new PointerEvent('pointerup', e(1))) })(" + of(".plan") + ")");
    CHECK(metres("1.0"));
    js("(" + of(".d") + ".value = '1.2', " + of(".here") + ".click(), 1)");
    CHECK(metres("1.2") && says(of(".pts") + ".children.length", "1"));
    js("(" + of(".reset") + ".click(), 1)");
    CHECK(metres("1.0") && says(of(".pts") + ".children.length", "0"));
    std::puts("PASS HS-04 the sound bubble: she keeps what a button, a drag and Save make of it");

    CHECK(rig.supervisor->end());
    return 0;
}
