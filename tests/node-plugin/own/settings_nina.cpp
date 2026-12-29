// The car's settings page with Nina's own node, all real but her language model (scripts/with-nina settings).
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
    const auto go = [&](const char* group, const char* subject) {
        return rig.core->ask(QString("view settings ") + group) == "ok" && says(QString("(b => b ? (b.click(), 'there') : 'none')([...document.querySelectorAll('#subjects button')].find(b => b.ariaLabel === '%1'))").arg(subject), "there");
    };
    const auto press = [&](const QString& words) {
        return says(QString("(b => b && !b.disabled ? (b.click(), 'pressed') : 'none')([...document.querySelectorAll('#card button')].find(b => (b.ariaLabel || b.querySelector('b')?.innerText || b.innerText).trim() === '%1'))").arg(words), "pressed");
    };
    const auto on = [](const char* title) { return QString("[...document.querySelectorAll('.sw')].find(b => b.querySelector('b').innerText === '%1')?.ariaChecked").arg(title); };
    CHECK(go("nina", "Speaking up") && says(on("Do not disturb"), "false"));
    js("(globalThis.state = null, __ninaTransport.call('', '/api/state').then(s => state = s, e => state = String(e)), 1)");
    CHECK(says("state !== null", "true"));
    std::printf("her state: %s\n", qPrintable(js("JSON.stringify(state)")));
    rig.core->ask("grab settings nina-settings-real");  // with TEST_UNDECLARED_OUTPUTS_DIR
    std::printf("her subjects: %s\n", qPrintable(js("[...document.querySelectorAll('#subjects button')].map(b => b.ariaLabel).join()")));
    CHECK(go("plugins", "Skills") && says("!!document.querySelector('[data-tile=settings]')", "true"));
    std::printf("the tiles: %s\n", qPrintable(js("[...document.querySelectorAll('.tile')].map(t => t.innerText.replace(/\\s+/g, ' ')).join(' | ')")));
    rig.core->ask("grab settings nina-plugins-real");
    std::puts("PASS HS-01 her own node answers, and the page is drawn from her state");

    js("(globalThis.heard = [], __ninaTransport.stream().addEventListener('ev', m => heard.push(JSON.parse(m.data))), 1)");
    CHECK(go("nina", "Speaking up") && press("Do not disturb"));
    CHECK(says("heard.some(e => e.ev === 'settings' && e.dnd?.on === true)", "true") && says(on("Do not disturb"), "true"));
    CHECK(press("Quiet time") && says("document.querySelector('.time b')?.innerText", "22:00") && says("heard.some(e => e.dnd?.spans?.length === 1)", "true"));
    std::puts("PASS HS-02 do not disturb is switched on, and a time is added: she keeps both and tells it");

    const auto refused = [&](const char* path, const char* body) {
        js(QString("(globalThis.got = null, __ninaTransport.call('', '%1', %2).then(r => got = r, e => got = {gone: 1}), 1)").arg(path, body));
        const bool so = Rig::wait([&] { return js("typeof got?.error") == "string"; });
        std::printf("%s %s: %s\n", path, body, qPrintable(js("JSON.stringify(got)")));
        return so;
    };
    CHECK(refused("/api/do", "{action: 'temperament', arg: '{}'}") && refused("/api/do", "{action: 'play', arg: ''}") && refused("/api/guest", "{}"));
    std::puts("PASS HS-03 what a car's settings do not have is refused with a word");
    // The sound bubble, as she keeps it: by a button, by a drag of the knob, and the point that the person saves.
    CHECK(go("nina", "Sound bubble"));
    const auto metres = [&](const char* want) { return says("document.querySelector('#knob strong').textContent", QString(want) + " m"); };
    CHECK(metres("1.0"));  // nina-car-try's file has none: her dialogue's own. A car starts at 2 (car.yaml)
    CHECK(press("Louder") && metres("1.4"));
    CHECK(rig.core->ask("drag settings page -40 20 " + js("(r => [r.x + r.width / 2, r.y + r.height * .12].join(' '))(document.getElementById('knob').getBoundingClientRect())")) == "ok");
    CHECK(says("parseFloat(document.querySelector('#knob strong').textContent) < 1.4", "true"));
    CHECK(press("Fit to seat") && press("Keep this distance") && says("document.querySelectorAll('#plan circle').length", "3") && metres("1.2"));
    CHECK(press("Fit to seat") && press("Forget 1 point") && press("Back") && says("document.querySelectorAll('#plan circle').length", "2") && metres("1.0"));
    std::puts("PASS HS-04 the sound bubble: she keeps what a button, a drag and Save make of it");

    CHECK(rig.supervisor->end());
    return 0;
}
