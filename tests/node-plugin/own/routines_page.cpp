// Nina's routines as a page: Nina Live's own list, unchanged, over a node that stands in for hers. All else is real: Theia, IVI
// Core, the engine.
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    auto& mine = rig.plugin("routines");
    const auto file = rig.root + "/routines";
    mine.env["IVX_ROUTINES_STANDIN"] = file;
    const auto routine = [](const char* id, const char* name, const char* when, const char* what, const char* on, qint64 last = 0) {
        return QByteArray(id) + "|" + name + "|" + when + "|" + what + "|" + on + "|" + QByteArray::number(last) + "\n";
    };
    CHECK(write(file, "") && rig.start() && rig.show(mine, "full"));
    auto& core = *rig.core;
    const auto js = [&](const QString& what) { return core.ask("page routines " + what); };
    const auto says = [&](const QString& what, const QString& want) {
        const bool so = rig.wait([&] { return js(what) == want; }, 15000);
        if (!so) qCritical() << what << js(what);
        return so;
    };
    const QString inner = "document.querySelector('nina-domain-card')?.shadowRoot?.querySelector('.inner')", rows = inner + "?.querySelectorAll('li')";
    const auto in = [&](int row, const char* part) { return rows + QString("?.[%1]?.querySelector('%2')").arg(row).arg(part); };
    const auto cell = [&](int row, const char* part) { return in(row, part) + "?.textContent"; };
    const QString line = "document.querySelector('main > p')?.textContent";
    CHECK(says(inner + "?.textContent", "Ask Nina for one: “every weekday at half past seven heat the cabin to 22 degrees”.") && core.says("routines", "routines.line", "none kept"));
    CHECK(js(line) == "");
    std::puts("PASS RO-01 none: it says so, and how to have one");

    const auto morning = routine("morning_heating", "morning heating", "at 07:30, weekdays", "Climate: driver 22 °C, passenger 22 °C", "on", 1700000000),
               news = routine("evening_news", "evening <b>news</b>", "at 18:00, daily", "News", "off"),
               stuck = routine("hers", "Hers alone", "at 06:00, daily", "Radio: jazz", "on");
    CHECK(write(file, morning + news + stuck));
    CHECK(says(rows + "?.length", "3") && says(cell(0, ".n"), "morning heating") && core.says("routines", "routines.line", "2 on of 3"));
    CHECK(js(cell(1, ".n")) == "evening <b>news</b>" && js(cell(1, ".w")) == "at 18:00, daily: News");
    CHECK(js(cell(0, ".w")).startsWith("at 07:30, weekdays: Climate: driver 22 °C, passenger 22 °C · ran "));
    CHECK(js(cell(0, "button")) == "on" && js(cell(1, "button")) == "off" && js(line).startsWith("They run only while the car is on."));
    CHECK(js("document.documentElement.scrollWidth <= innerWidth") == "true" && core.ask("grab routines routines") == "ok");
    std::puts("PASS RO-02 it comes by itself: each one's name, when it starts, what it does, when it last ran, on or off");

    // Day and night (ivx-docs IVX-HMI-DAY v0.1 §6): Live's list in the car's palettes (live-look.js), a row's words those of the mode
    // and read on the page's ground, measured; at its place's size on the car's screen a picture of each.
    const QString what = in(0, ".n"), hue = "(e => e && [getComputedStyle(e).color, getComputedStyle(document.documentElement).getPropertyValue('--ivx-text').trim()].join(' '))(" + what + ")";
    js("(globalThis.ratio = (a, b) => { const lum = s => s.match(/[\\d.]+/g).slice(0, 3).map(v => v / 255).map(v => v <= .04045 ? v / 12.92 : ((v + .055) / 1.055) ** 2.4)"
       ".reduce((t, v, i) => t + v * [.2126, .7152, .0722][i], 0); const [x, y] = [lum(a), lum(b)].sort((p, q) => q - p); return ((x + .05) / (y + .05)).toFixed(2) }, 1)");
    js("(globalThis.ground = () => { const d = globalThis.probe ??= document.body.appendChild(document.createElement('i')); d.style.background = 'var(--ivx-bg)'; return getComputedStyle(d).backgroundColor }, 1)");
    const QString read = "ratio(getComputedStyle(" + what + ").color, ground())";
    // One that is off is read too: its words as they are seen, what is above them in the page fading them counted in.
    js("(globalThis.seen = e => { let o = 1; for (let p = e; p; p = p.parentElement) o *= getComputedStyle(p).opacity; const rgb = s => s.match(/[\\d.]+/g).slice(0, 3).map(Number), g = rgb(ground());"
       " return ratio(`rgb(${rgb(getComputedStyle(e).color).map((v, i) => v * o + g[i] * (1 - o))})`, ground()) }, 1)");
    // The second line of one that is on, as it is seen: Live's page fades it.
    const auto onRead = [&] {
        const auto does = js("seen(" + in(0, ".w") + ")");
        qInfo() << "the second line of a row that is on" << does;
        return js(rows + "?.[0]?.className") != "off" && does.toDouble() >= 4.5;
    };
    const auto offRead = [&] {
        const auto name = js("seen(" + in(1, ".n") + ")"), does = js("seen(" + in(1, ".w") + ")"), weight = js("getComputedStyle(" + in(1, ".n") + ").fontWeight");
        const bool so = js(rows + "?.[1]?.className") == "off" && name.toDouble() >= 4.5 && does.toDouble() >= 4.5 && weight == "400";
        if (!so) qCritical() << "the row that is off" << name << does << weight;
        return so;
    };
    CHECK(core.ask("room routines two_thirds") == "ok" && says("innerWidth", "908"));
    CHECK(says(hue, "rgb(147, 161, 161) #93a1a1") && js(read).toDouble() >= 5.6 && onRead() && offRead() && core.ask("grab routines routines-night") == "ok");
    CHECK(core.ask("mode day") == "ok" && says(hue, "rgb(7, 54, 66) #073642") && js(read).toDouble() >= 12 && onRead() && offRead() && core.ask("grab routines routines-day") == "ok");
    CHECK(core.ask("mode night") == "ok" && says(hue, "rgb(147, 161, 161) #93a1a1"));
    std::puts("PASS RO-09 day and night: Live's list in the car's palettes, its words read on their ground, the second line of one that is on and those of one that is off too");

    js(in(0, "button") + ".click()");
    CHECK(says(cell(0, "button"), "off") && core.says("routines", "routines.line", "1 on of 3"));
    js(in(1, "button") + ".click()");
    CHECK(says(cell(1, "button"), "on") && core.says("routines", "routines.line", "2 on of 3"));
    std::puts("PASS RO-03 a press turns one off, and one on: her node is asked, and the list is what it tells");

    js(in(2, "button") + ".click()");
    CHECK(says(cell(2, ".w.err"), "I have no such routine to turn off.") && js(cell(2, "button")) == "on");
    std::puts("PASS RO-04 one that she does not turn off stays, with her sentence in its row");

    js(in(1, ".rm") + ".click()");
    CHECK(js(cell(1, ".rm")) == "remove?" && js(rows + "?.length") == "3");
    js(in(1, ".rm") + ".click()");
    CHECK(says(rows + "?.length", "2") && js(cell(1, ".n")) == "Hers alone");
    std::puts("PASS RO-05 the second press on Remove forgets it, the first asks");

    QByteArray many;
    for (int i = 1; i <= 14; ++i) many += routine(("r" + QByteArray::number(i)).constData(), "One of many", "at 07:00, daily", "News", "on");
    CHECK(write(file, many) && says(rows + "?.length", "12") && core.says("routines", "routines.line", "14 kept") && js(line).startsWith("And 2 more: ask Nina which."));
    CHECK(write(file, morning) && says(rows + "?.length", "1"));
    std::puts("PASS RO-06 more than the page holds: it says how many; one that is gone is gone");

    CHECK(rig.kill(mine) && says("ivx.available", "true") && says(rows + "?.length", "1"));
    std::puts("PASS RO-07 her process is killed: the list is there again");

    // Its page is Agenda's fifth view in the top bar (IVX-HMI-BAR): it has no launcher and no card on Home.
    CHECK(core.ask("show routines card").startsWith("no view") && Rig::kinds(mine) == QStringList{"full"});
    CHECK(mine.manifest.ui["launcher"] == false && mine.manifest.ui["menu_of"].toObject()["plugin"] == "agenda");
    std::puts("PASS RO-08 no card on Home and no launcher: a view of Agenda's");
    CHECK(rig.supervisor->end());
    return 0;
}
