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
    CHECK(js("__ninaTransport.stream().constructor.name") == "EventTarget" && js(part(".greetw", "closest('.row').style.display")) == "none");
    CHECK(says(card.arg(".bg img") + "?.naturalWidth > 0", "true") && js(card.arg(".icon ha-icon") + "?.querySelector('svg') !== null") == "true");
    CHECK(says("document.querySelector('nina-persona-card').shadowRoot.querySelector('.who').value", "nina"));
    CHECK(says("innerHeight === Math.ceil(document.body.getBoundingClientRect().height) && innerHeight > 300", "true"));
    rig.wait([] { return false; }, 2500);  // its picture comes up
    CHECK(core.ask("grab settings nina-settings") == "ok");
    std::puts("PASS NS-01 Live's card is drawn, from her state");

    js("(" + part(".dndw", "click()") + ", 1)");
    js("(globalThis.heard = [], __ninaTransport.stream().addEventListener('ev', m => heard.push(JSON.parse(m.data))), 1)");
    CHECK(js("['.persona', '.w0', '.save', '.dndw'].map(n => " + card.arg("' + n + '").replace("?.shadowRoot?", ".shadowRoot") + ".closest('.row').style.display).join()") == "none,none,none,");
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
    CHECK(rig.supervisor->end());
    return 0;
}
