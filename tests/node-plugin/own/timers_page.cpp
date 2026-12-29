// Nina's timers as a page: Nina Live's own list, unchanged, over a node that stands in for hers. All else is real: Theia, IVI
// Core, the engine.
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    auto& mine = rig.plugin("timers");
    const auto file = rig.root + "/timers";
    mine.env["IVX_TIMERS_STANDIN"] = file;
    const auto now = QDateTime::currentSecsSinceEpoch();
    const auto timer = [&](int number, qint64 in, const char* what, const char* back = "") {
        return QByteArray::number(number) + "|" + QByteArray::number(in ? now + in : 0) + "|" + what + "|" + back + "\n";
    };
    CHECK(write(file, "") && rig.start() && rig.show(mine, "full"));
    auto& core = *rig.core;
    const auto js = [&](const QString& what) { return core.ask("page timers " + what); };
    const auto says = [&](const QString& what, const QString& want) {
        const bool so = rig.wait([&] { return js(what) == want; }, 15000);
        if (!so) qCritical() << what << js(what);
        return so;
    };
    const QString inner = "document.querySelector('nina-domain-card')?.shadowRoot?.querySelector('.inner')", rows = inner + "?.querySelectorAll('li')";
    const auto cell = [&](int row, const char* part) { return rows + QString("?.[%1]?.querySelector('.%2')?.textContent").arg(row).arg(part); };
    CHECK(says(inner + "?.textContent", "Ask Nina for one: “a timer for ten minutes”.") && core.says("timers", "timers.line", "none running"));
    const QString words = "(s => s.color + '|' + s.textShadow)(getComputedStyle(" + inner + ".querySelector('.vl')))";
    for (const auto& [mode, ink] : {std::pair("day", "rgb(88, 110, 117)|none"), std::pair("night", "rgb(131, 148, 150)|none")})      // on the page's own ground
        CHECK(core.ask(QString("mode ") + mode) == "ok" && says(words, ink) && core.ask("tall timers timers.scene.0") == "nothing" && core.ask(QString("grab timers timers-none-") + mode) == "ok");
    std::puts("PASS TI-01 none: it says so, and how to have one");

    CHECK(write(file, timer(3, 245, "Tea") + timer(1, 5400, "Bread <b>out</b>") + timer(4, 90000, "Medicine", "every day") + timer(2, 0, "Milk", "when I am home")));
    CHECK(says(rows + "?.length", "4") && says(cell(0, "what"), "Tea") && core.says("timers", "timers.line", "4 set"));
    CHECK(js(cell(1, "what")) == "Bread <b>out</b>" && js(cell(3, "left")) == "when I am home" && js(cell(2, "left")).startsWith("every day · next "));
    CHECK(js(cell(1, "left")).startsWith("1 h 2"));
    const auto left = js(cell(0, "left"));
    CHECK(left.startsWith("4:0") || left.startsWith("3:"));
    CHECK(rig.wait([&] { return js(cell(0, "left")) != left; }, 5000));
    CHECK(js("document.documentElement.scrollWidth <= innerWidth") == "true" && core.ask("grab timers timers") == "ok");
    std::puts("PASS TI-02 it comes by itself: what each is for, its time counted down, or how it comes back");

    QByteArray many;
    for (int i = 1; i <= 14; ++i) many += timer(i, 600 * i, "One of many");
    CHECK(write(file, many) && says(rows + "?.length", "12") && core.says("timers", "timers.line", "14 set"));
    CHECK(write(file, timer(3, 245, "Tea")) && says(rows + "?.length", "1") && core.says("timers", "timers.line", "1 set"));
    std::puts("PASS TI-03 more than the card holds: their number is still right; one that is gone is gone");

    CHECK(rig.kill(mine) && says(rows + "?.length", "1") && says("ivx.available", "true"));
    CHECK(write(file, timer(5, 500, "Eggs")) && says(cell(0, "what"), "Eggs"));
    std::puts("PASS TI-04 her process is killed: the list is there again, and goes on");

    // Its page is Agenda's fourth view in the top bar (IVX-HMI-BAR): it has no launcher and no card on Home.
    CHECK(core.ask("show timers card").startsWith("no view") && Rig::kinds(mine) == QStringList{"full"});
    CHECK(mine.manifest.ui["launcher"] == false && mine.manifest.ui["menu_of"].toObject()["plugin"] == "agenda");
    std::puts("PASS TI-05 no card on Home and no launcher: a view of Agenda's");
    CHECK(rig.supervisor->end());
    return 0;
}
