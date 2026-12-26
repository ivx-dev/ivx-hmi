// The panels of a plugin as a page (ivi-core/web): the counter and test-air, whose installed folders are given web/ in
// place of their QML; test-air keeps it for the full one, and only its card is the page. All real: the engine, IVI Core, the views' nodes, the plugins.
#include "Rig.h"

static const QByteArray Page = R"(<!doctype html><meta charset="utf-8">
<style>body { margin: 0; color: white } button { display: block; width: 100%; height: 120px }</style>
<script src="/-/ivx.js"></script>
<button id="add">?</button>
<div id="more" hidden></div>
<script type="module" src="page.js"></script>
)";
static const QByteArray Script = R"(
const add = document.getElementById("add")
const show = () => {
    add.textContent = ivx.state.count ?? "none"
    ivx.look({line: ivx.available ? "On a page" : "Away"})
}
ivx.addEventListener("state", show)
show()
add.onclick = async () => { globalThis.answered = await ivx.call("add", {more: 1}) }
globalThis.tried = {}
globalThis.reach = async (name, url) => {
    tried[name] = "asked"
    try { const r = await fetch(url); tried[name] = r.ok ? "open: " + (await r.text()).slice(0, 40) : "shut" } catch { tried[name] = "shut" }
}
)";

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    const auto at = [&](const Plugin& p, const char* file) { return rig.root + "/plugins/" + p.name + "/" + file; };
    const auto paged = [&](Plugin& p, bool one = false) {
        QFile yaml(at(p, "plugin.yaml"));
        if (!yaml.open(QIODevice::ReadOnly)) return false;
        auto text = QString::fromUtf8(yaml.readAll());
        yaml.close();
        if (!one) text.replace(QRegularExpression("\n  qml: [^\n]*"), "\n  web: true");
        text.replace("ivx-view/2]", "ivx-view/2, web-view/1]");
        text.replace(QRegularExpression("\n  presentations:.*", QRegularExpression::DotMatchesEverythingOption),
                     QString("\n  presentations: [{id: full, kind: full}, {id: card, kind: card%1}, {id: pane, kind: pane, folded: stays%1}]\n").arg(one ? ", web: true" : ""));
        return QDir().mkpath(at(p, "web")) && write(at(p, "web/index.html"), Page) && write(at(p, "web/page.js"), Script) &&
               QFile::link(at(p, "plugin.yaml"), at(p, "web/outside.json")) && write(at(p, "plugin.yaml"), text.toUtf8());
    };
    auto& counter = rig.plugin("counter");
    auto& air = rig.plugin("test-air");

    // What a plugin.yaml may not say.
    CHECK(paged(counter) && paged(air, true));
    QFile yaml(at(counter, "plugin.yaml"));
    CHECK(yaml.open(QIODevice::ReadOnly));
    const auto good = yaml.readAll();
    yaml.close();
    const auto refused = [&](const char* old, const char* now, const char* why) {
        const bool put = write(at(counter, "plugin.yaml"), QByteArray(good).replace(old, now));
        const auto read = ivx::readPlugin(rig.root + "/plugins/counter");
        if (!read.reason.contains(why)) qCritical() << read.reason;
        return put && read.outcome == ivx::PluginRead::Refused && read.reason.contains(why);
    };
    CHECK(refused("web: true", "web: true\n  qml: Counter.View", "not both") && refused("web: true", "web: 1", "view.web is true"));
    CHECK(refused("kind: card}", "kind: card, web: true}", "of a view that has qml"));
    const auto each = QByteArray(good).replace("web: true", "qml: Counter.View").replace("kind: full}", "kind: full, web: true}").replace("kind: card}", "kind: card, web: true}").replace("folded: stays}", "folded: stays, web: true}");
    CHECK(refused(good.constData(), each.constData(), "every presentation is a page"));
    CHECK(refused(", web-view/1", "", "web-view/1"));
    CHECK(QFile::rename(at(counter, "web/index.html"), at(counter, "web/x")) && refused("", "", "no web/index.html"));
    CHECK(QFile::rename(at(counter, "web/x"), at(counter, "web/index.html")) && write(at(counter, "plugin.yaml"), good));
    std::puts("PASS WP-01 a page in plugin.yaml: with web/index.html and web-view/1, and no QML beside it");

    // Which of the two forms a view has is read off its files; both at once is said, and not found out by a view that fails.
    const auto form = [&](std::initializer_list<const char*> files) {
        static int number = 0;
        const auto folder = rig.root + "/form" + QString::number(++number);
        QDir().mkpath(folder);
        for (const auto* file : files) write(folder + "/" + file, "x");
        return ivx::viewForm(folder);
    };
    CHECK(form({"Simple.qml", "Full.qml", "Card.qml"}).faces && !form({"Panel.qml", "Pane.qml"}).faces && !form({"Panel.qml", "Full.qml"}).faces);
    CHECK(form({"Panel.qml", "Pane.qml"}).problem.isEmpty() && form({"Simple.qml", "Full.qml"}).problem.isEmpty() && form({"Card.qml"}).problem.isEmpty());
    CHECK(form({"Panel.qml", "Pane.qml", "Simple.qml", "Full.qml"}).problem.contains("called otherwise") && form({"Simple.qml"}).problem.contains("one is not there"));
    std::puts("PASS WP-15 a module with both forms of a view, or with half of one: refused, and the sentence says why");

    CHECK(rig.start() && rig.show(counter, "card"));
    auto& core = *rig.core;
    const auto js = [&](const char* plugin, const QString& what) { return rig.core->ask(QString("page %1 ").arg(plugin) + what); };
    const auto says = [&](const char* plugin, const QString& what, const QString& want) {
        const bool so = rig.wait([&] { return js(plugin, what) == want; }, 15000);
        if (!so) qCritical() << plugin << what << js(plugin, what);
        return so;
    };
    const auto count = [&] { return QString::number(rig.core->see("counter")["state"].toObject()["count"].toInt()); };
    const auto Shown = "document.getElementById('add')?.textContent";
    CHECK(says("counter", Shown, count()) && says("counter", "ivx.kind", "card"));
    CHECK(rig.wait([&] { return core.ask("text counter counter.line") == "On a page"; }));
    CHECK(rig.wait([&] { return core.ask("tall counter page") == "120"; }));
    CHECK(core.ask("grab counter counter-page") == "ok");
    js("counter", "(globalThis.mine = 1, 1)");
    for (const char* room : {"third", "whole", "two_thirds"}) CHECK(core.ask(QString("room counter ") + room) == "ok" && says("counter", "ivx.room", room));
    CHECK(js("counter", "globalThis.mine") == "1" && core.ask("show counter card") == "ok" && says("counter", Shown, count()));
    std::puts("PASS WP-14 a page hears which room it has, and is not loaded anew for it");
    std::puts("PASS WP-02 the page has the plugin's state; its line stands in the native head, and the card is as high as the page");

    const auto was = count().toInt();
    CHECK(core.press("counter", "page") && says("counter", Shown, QString::number(was + 1)));
    CHECK(says("counter", "globalThis.answered?.done", "true"));
    // More at once than the 8 that Core takes from one panel: the others are not made, and the page is told. The plugin stands
    // still meanwhile, or a slow page could have each answered before it makes the next.
    const int still = Rig::pid(counter);
    CHECK(still && ::kill(still, SIGSTOP) == 0);
    js("counter", "(globalThis.wrong = 0, Array.from({length: 40}, () => ivx.call('now').catch(e => wrong += e.message === 'no answer')), 1)");
    CHECK(says("counter", "wrong >= 32", "true") && says("counter", "globalThis.answered?.done", "true"));
    ::kill(still, SIGCONT);     // if the supervisor has not set another in its place
    CHECK(rig.wait([&] { return Rig::pid(counter) != 0; }) && says("counter", "ivx.available", "true"));
    std::puts("PASS WP-03 a finger on the page: the plugin's node is called, the page has its answer and the new state");

    CHECK(rig.show(air, "card") && says("test-air", "ivx.state.zones.length", "3"));
    const std::pair<const char*, const char*> shut[] = {
        {"web", "https://example.com/"}, {"here", "http://127.0.0.1:80/"}, {"file", "file:///etc/hostname"},
        {"other", "ivx-card://counter/page.js"}, {"none", "ivx-card://nobody/index.html"}, {"above", "/../plugin.yaml"},
        {"linked", "/outside.json"}, {"missing", "/no.js"}};
    for (const auto& [name, url] : shut) {
        js("test-air", QString("(reach('%1', '%2'), 1)").arg(name).arg(url));
        CHECK(says("test-air", QString("tried.%1").arg(name), "shut"));
    }
    js("test-air", "(reach('own', '/page.js'), 1)");
    CHECK(says("test-air", "tried.own.slice(0, 5)", "open:"));
    js("test-air", "(location.href = 'https://example.com/', 1)");
    js("test-air", "(new WebSocket('ws://127.0.0.1:1/').onerror = () => globalThis.socket = 'shut', 1)");
    CHECK(says("test-air", "socket", "shut") && js("test-air", "location.host") == "test-air");
    std::puts("PASS WP-04 no network, no file of the device, no other plugin's address: a page has its own folder and its own node");

    CHECK(rig.kill(counter) && says("counter", "ivx.available", "true") && says("counter", Shown, count()));
    std::puts("PASS WP-05 the plugin's process is killed: the page is told, and has the state of the new one");

    QStringList before;     // one of a page that was closed may still be ending
    if (!rig.wait([&] { return (before = Rig::renderers()).size() == 1; }, 15000)) qCritical() << before;
    CHECK(before.size() == 1 && ::kill(before[0].toInt(), SIGKILL) == 0);
    CHECK(rig.wait([&] { const auto now = Rig::renderers(); return now.size() == 1 && now != before; }, 15000));
    CHECK(says("counter", Shown, count()) && says("test-air", "ivx.state.zones.length", "3"));
    std::puts("PASS WP-06 two pages, one renderer; it is killed, and both pages are there again by themselves");

    CHECK(core.ask("close counter") == "gone" && core.ask("close test-air") == "gone");
    CHECK(rig.show(counter, "full") && says("counter", "ivx.kind", "full") && says("counter", Shown, count()));
    std::puts("PASS WP-07 closed, the views are unloaded; shown again, whole");

    CHECK(rig.show(air, "card") && says("test-air", "ivx.state.zones.length", "3") && core.ask("close test-air") == "gone");
    CHECK(rig.show(air, "full") && js("test-air", "1") != "1" && core.says("test-air", "test-air.line", "a stand-in, for tests") && core.ask("close test-air") == "gone");
    std::puts("PASS WP-10 one plugin has a page for its card and QML for the full one");

    // Folded away is not left: the page knows it by the time it is hidden, each time, and goes on.
    CHECK(rig.show(air, "pane") && says("test-air", "ivx.kind + ivx.folded + document.hidden", "panefalsefalse"));
    js("test-air", "(globalThis.log = '', document.onvisibilitychange = () => log += document.hidden ? ivx.folded ? 'f' : 'LEFT' : 's', globalThis.beats = 0,"
                   " setInterval(() => ++beats, 50), 1)");
    QString expected;
    for (int i = 0; i < 10; ++i) {
        expected += "fs";
        CHECK(core.ask("fold test-air yes") == "ok" && says("test-air", "ivx.folded + '' + document.hidden + log.endsWith('f')", "truetruetrue"));
        CHECK(core.ask("fold test-air no") == "ok" && says("test-air", "ivx.folded + '' + document.hidden", "falsefalse"));
    }
    CHECK(says("test-air", "log", expected));
    CHECK(core.ask("fold test-air yes") == "ok" && says("test-air", "document.hidden", "true"));
    const auto beats = js("test-air", "beats").toInt();
    CHECK(rig.wait([&] { return js("test-air", "beats").toInt() > beats + 2; }, 8000) && core.ask("close test-air") == "gone");
    std::puts("PASS WP-11 a page in the left pane that is folded away: told before it is hidden, not loaded anew, and it runs on");

    // A field for text, in a component's own tree as Live's cards have theirs.
    js("counter", "(globalThis.changes = 0, more.hidden = false, more.attachShadow({mode: 'open'}).innerHTML = '<input value=old style=\"width: 100%; height: 60px\">',"
                  " globalThis.input = more.shadowRoot.firstChild, input.onchange = () => ++changes, 1)");
    CHECK(core.press("counter", "#more") && core.ask("type abc") == "ok");
    QTest::qWait(300);
    CHECK(js("counter", "ivx.typing + input.value + (more.shadowRoot.activeElement === input)") == "falseoldfalse");
    CHECK(core.ask("parked yes") == "ok" && says("counter", "ivx.typing", "true") && core.press("counter", "#more") && core.ask("type abc") == "ok");
    CHECK(says("counter", "input.value.includes('abc')", "true"));
    CHECK(core.ask("parked no") == "ok" && says("counter", "ivx.typing + input.value + changes + (more.shadowRoot.activeElement === input)", "falseold0false"));
    std::puts("PASS WP-08 text is typed only while the car is known to be parked; what was begun is not kept");

    // 320 MiB of its own, after the answer to this.
    const auto eat = [&](int of = 40) { js("counter", "(setTimeout(() => globalThis.eaten = Array.from({length: " + QString::number(of) + "}, () => new Float64Array(1 << 20).fill(1)), 50), 1)"); };
    // Much, but not too much (128 MiB more): while it is looked at it stays, and while something goes on in it; then not. That
    // is no fault of the page: the three ends below are still allowed.
    const auto large = Rig::renderers();
    eat(16);
    QTest::qWait(8000);
    CHECK(large.size() == 1 && Rig::renderers() == large && js("counter", "eaten.length") == "16");
    js("counter", "(ivx.look({on: true}), 1)");
    CHECK(core.ask("hide counter") == "ok");
    QTest::qWait(8000);
    CHECK(Rig::renderers() == large);
    js("counter", "(ivx.look({on: false}), 1)");
    // Not loaded again until it is seen (Page.qml, `unseen`: so loaded, the settings page stayed blank on the car, 26 Dec 2026).
    CHECK(rig.wait([&] { return Rig::renderers() != large; }, 15000));
    QTest::qWait(3000);
    CHECK(Rig::renderers().isEmpty() && core.ask("unhide counter") == "ok");
    CHECK(says("counter", Shown, count()) && says("counter", "typeof eaten", "undefined"));
    std::puts("PASS WP-13 much memory: a new process when nobody looks at a page and nothing goes on in one, and not before; the page is loaded again when it is seen");

    for (int time = 1; time <= 3; ++time) {
        const auto old = Rig::renderers();
        CHECK(old.size() == 1);
        eat();
        CHECK(rig.wait([&] { return !Rig::renderers().contains(old[0]); }, 15000));
        if (time < 3) CHECK(rig.wait([&] { return Rig::renderers().size() == 1; }, 15000) && says("counter", Shown, count()));
    }
    CHECK(rig.wait([&] { return core.ask("text counter counter.line") == "Its page has stopped"; }));
    QTest::qWait(3000);
    CHECK(Rig::renderers().isEmpty() && core.see("counter")["available"].toBool() && core.ask("grab counter counter-stopped") == "ok");
    CHECK(core.press("counter", "page.start") && says("counter", Shown, count()));
    CHECK(rig.wait([&] { return core.ask("text counter counter.line") == "On a page"; }));
    std::puts("PASS WP-09 a page that takes too much is ended; the third time it stays away and says so, until a person starts it again");

    // One page for all its places, for a plugin that says so.
    CHECK(QFile::remove(at(counter, "plugin.yaml")) && write(at(counter, "plugin.yaml"), QByteArray(good).replace("web: true", "web: true\n  moves: true")));
    CHECK(rig.startCore());
    auto& again = *rig.core;
    CHECK(rig.show(counter, "card") && says("counter", "ivx.kind + ivx.available", "cardtrue"));
    js("counter", "(globalThis.log = '', globalThis.hid = 0, document.addEventListener('visibilitychange', () => hid += document.hidden), globalThis.beats = 0, setInterval(() => ++beats, 50), ivx.addEventListener('state', () => { if (!log.endsWith(ivx.kind + ' ')) log += ivx.kind + ' ' }), 1)");
    // What plays in it is begun once, and goes on through every place: that is what the log of the layout says (`starts`).
    CHECK(again.ask("starts counter") == "0" && js("counter", "(ivx.look({begun: Date.now()}), 1)") == "1" && rig.wait([&] { return again.ask("starts counter") == "1"; }));
    const auto place = [&] { return js("counter", "[innerWidth, innerHeight].join()"); };
    for (const char* kind : {"full", "card", "pane", "card", "full", "pane", "full", "card"}) {
        CHECK(again.ask(QString("show counter ") + kind) == "ok" && says("counter", "ivx.kind + document.hidden", QString(kind) + "false"));
        if (QString(kind) != "card") CHECK(rig.wait([&] { return again.ask("size counter 700 420") == "ok" && place().section(',', 1).toInt() > 300; }));
        const auto more = QString::number(count().toInt() + 1);
        CHECK(again.press("counter", "#add") && says("counter", Shown, more));
    }
    CHECK(js("counter", "log") == "full card pane card full pane full card " && js("counter", "beats").toInt() > 10);
    CHECK(js("counter", "hid") == "0" && again.ask("starts counter") == "1");
    CHECK(js("counter", "(ivx.look({begun: Date.now() + 1}), 1)") == "1" && rig.wait([&] { return again.ask("starts counter") == "2"; }));
    CHECK(rig.wait([&] { return Rig::renderers().size() == 1; }));
    CHECK(again.ask("show counter pane") == "ok" && again.ask("fold counter yes") == "ok" && says("counter", "ivx.folded + '' + document.hidden", "truetrue"));
    CHECK(again.ask("show counter card") == "ok" && says("counter", "ivx.kind + ivx.folded + document.hidden", "cardfalsefalse") && !js("counter", "log").isEmpty());
    CHECK(again.ask("close counter") == "gone" && rig.show(counter, "card") && says("counter", "typeof log + ivx.kind", "undefinedcard"));
    std::puts("PASS WP-12 one page is the card, the opened panel and the pane's in turn: never loaded anew, seen in each; ended with its plugin");
    CHECK(rig.supervisor->end());
    return 0;
}
