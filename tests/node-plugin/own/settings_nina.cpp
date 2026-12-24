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
    CHECK(rig.supervisor->end());
    return 0;
}
