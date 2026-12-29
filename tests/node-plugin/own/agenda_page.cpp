// What is coming, as a page: Nina Live's own list, unchanged, over a node that stands in for Nina's. All else is real: Theia,
// IVI Core, the engine.
#include "Rig.h"

#include <QTimeZone>
#include <tuple>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    auto& mine = rig.plugin("agenda");
    const auto file = rig.root + "/agenda";
    mine.env["IVX_AGENDA_STANDIN"] = file;
    enum Kind { Other, Event, Task, Timer, Routine };
    const auto today = QDate::currentDate();
    // By the zone of the system, as the page: the test may be given another one.
    const auto at = [](const QDate& day, int hour) { return day.startOfDay(QTimeZone(QTimeZone::systemTimeZoneId())).addSecs(hour * 3600).toSecsSinceEpoch(); };
    const auto one = [](Kind kind, qint64 when, const char* what, bool allDay = false) {
        return QByteArray::number(int(kind)) + "|" + QByteArray::number(when) + "|0|" + (allDay ? "1" : "0") + "|" + what + "\n";
    };
    const QByteArray nobody = "0\n", signedIn = "1\n", silent = "2\n";
    CHECK(write(file, nobody) && rig.start() && rig.show(mine, "full"));
    auto& core = *rig.core;
    const auto js = [&](const QString& what) { return core.ask("page agenda " + what); };
    const auto says = [&](const QString& what, const QString& want) {
        const bool so = rig.wait([&] { return js(what) == want; }, 15000);
        if (!so) qCritical() << what << js(what);
        return so;
    };
    const auto line = [&](const char* want) { return core.says("agenda", "agenda.line", want); };
    const QString inner = "document.querySelector('nina-domain-card')?.shadowRoot?.querySelector('.inner')", rows = inner + "?.querySelectorAll('li')";
    const auto cell = [&](int row, const char* part) { return rows + QString("?.[%1]?.querySelector('.%2')?.textContent").arg(row).arg(part); };
    const QString account = "document.querySelector('p')?.textContent";
    CHECK(says(inner + "?.textContent", "Nothing coming in the next two days.") && line("no calendar signed in"));
    CHECK(js(account) == "Without a calendar, only timers and routines are listed." && core.ask("grab agenda agenda-none") == "ok");
    // It stands on the page's own ground, with no picture behind it: in the ink of the mode, and no edge on it.
    const QString ink = "(s => s.color + '|' + s.textShadow)(getComputedStyle(%1))";
    for (const auto& [mode, words, second] : {std::tuple("day", "rgb(7, 54, 66)|none", "rgb(88, 110, 117)|none"), std::tuple("night", "rgb(147, 161, 161)|none", "rgb(131, 148, 150)|none")})
        CHECK(core.ask(QString("mode ") + mode) == "ok" && says(ink.arg(inner + "?.querySelector('.vl')"), words) && says(ink.arg("document.querySelector('p')"), second) &&
              core.ask("tall agenda agenda.scene.0") == "nothing" &&
              core.ask(QString("grab agenda agenda-none-") + mode) == "ok");
    std::puts("PASS AG-01 nobody is signed in: it says so, on its line and on the page");

    CHECK(write(file, nobody + one(Timer, QDateTime::currentSecsSinceEpoch() + 245, "Tea")) && says(cell(0, "what"), "Tea") && line("1 coming · no calendar signed in"));
    const auto left = js(cell(0, "left"));
    CHECK((left.startsWith("4:0") || left.startsWith("3:")) && rig.wait([&] { return js(cell(0, "left")) != left; }, 5000));
    std::puts("PASS AG-02 a timer of hers counts down there too");

    const auto tomorrow = today.addDays(1);
    CHECK(write(file, signedIn + one(Event, at(tomorrow, 10), "Dentist <i>Dr</i>") + one(Event, at(tomorrow, 0), "Holiday", true) + one(Task, at(tomorrow, 0), "Call the bank") +
                          one(Routine, at(tomorrow, 21), "Good night") + one(Other, 0, "Something new")));
    CHECK(says(rows + "?.length", "5") && line("5 coming") && js(account) == "");
    CHECK(js(cell(0, "what")) == "Dentist <i>Dr</i>" && js(cell(0, "left")).startsWith("tomorrow 10") && js(cell(1, "left")) == "tomorrow");
    CHECK(js(cell(2, "left")) == "due tomorrow" && js(cell(3, "left")).startsWith("tomorrow ") && js(cell(4, "left")) == "" && js(cell(4, "glyph")) == "•");
    CHECK(js("document.documentElement.scrollWidth <= innerWidth") == "true" && core.ask("grab agenda agenda") == "ok");
    std::puts("PASS AG-03 signed in: events, tasks and routines, each with its sign and when; an unknown kind too");

    // Day and night (ivx-docs IVX-HMI-DAY v0.1 §6): Live's list in the car's palettes (live-look.js), its rows' words those of the mode
    // and read on its ground, measured; a picture of each.
    const QString hue = "(e => e && [getComputedStyle(e).color, getComputedStyle(document.documentElement).getPropertyValue('--ivx-text').trim()].join(' '))(" + rows + "?.[0]?.querySelector('.what'))";
    js("(globalThis.ratio = (a, b) => { const lum = s => s.match(/[\\d.]+/g).slice(0, 3).map(v => v / 255).map(v => v <= .04045 ? v / 12.92 : ((v + .055) / 1.055) ** 2.4)"
       ".reduce((t, v, i) => t + v * [.2126, .7152, .0722][i], 0); const [x, y] = [lum(a), lum(b)].sort((p, q) => q - p); return ((x + .05) / (y + .05)).toFixed(2) }, 1)");
    js("(globalThis.ground = () => { const d = globalThis.probe ??= document.body.appendChild(document.createElement('i')); d.style.background = 'var(--ivx-bg)'; return getComputedStyle(d).backgroundColor }, 1)");
    const QString read = "ratio(getComputedStyle(" + rows + "[0].querySelector('.what')).color, ground())";
    CHECK(says(hue, "rgb(147, 161, 161) #93a1a1") && js(read).toDouble() >= 5.6 && core.ask("grab agenda agenda-night") == "ok");
    CHECK(core.ask("mode day") == "ok" && says(hue, "rgb(7, 54, 66) #073642") && js(read).toDouble() >= 12 && core.ask("grab agenda agenda-day") == "ok");
    CHECK(core.ask("mode night") == "ok" && says(hue, "rgb(147, 161, 161) #93a1a1"));
    std::puts("PASS AG-09 day and night: Live's list in the car's palettes, its words read on the ground of each");

    CHECK(write(file, silent + one(Event, at(tomorrow, 10), "Dentist")) && says(account, "The calendar does not answer. Its events may be old."));
    CHECK(line("1 coming · the calendar does not answer"));
    QByteArray many = signedIn;
    for (int i = 1; i <= 15; ++i) many += one(Task, at(tomorrow, 0), "One of many");
    CHECK(write(file, many) && says(rows + "?.length", "12") && line("15 coming"));
    std::puts("PASS AG-04 the calendar's silence is said; more than the card holds: their number is still right");

    // What its views open (the top bar's buttons, IVX-HMI-BAR): the page has no buttons for them, nor any to close them. The node
    // knows none of it at first.
    const auto press = [&](const QString& what) {
        const auto where = js("(r => [r.x + r.width / 2, r.y + r.height / 2].join(' '))(" + what + ".getBoundingClientRect())");
        const bool ok = core.ask("touch agenda " + where) == "ok";
        QTest::qWait(500);
        return ok;
    };
    const QString large = "document.querySelector('#nina-expand')";
    const auto view = [&](const char* which) {  // and, as after a press, the panel has grown to its size (nina-expand.js)
        const bool ok = core.ask(QString("view agenda ") + which) == "ok";
        QTest::qWait(500);
        return ok;
    };
    const auto list = [&] { return view("") && says(large + " === null", "true"); };  // its own page again
    const QString in = "document.querySelector('#nina-expand nina-%1-card')?.shadowRoot";
    const auto of = [&](const char* panel, const char* what) { return in.arg(panel) + QString("?.querySelector('%1')").arg(what); };
    const auto count = [&](const char* panel, const char* what) { return in.arg(panel) + QString("?.querySelectorAll('%1').length").arg(what); };
    const auto seen = [&](const char* panel, const char* what) { return "(" + of(panel, what) + "?.checkVisibility() ?? false)"; };
    CHECK(write(file, nobody) && says("ivx.state.account", "notSignedIn"));
    CHECK(js("document.querySelector('nina-domain-card').shadowRoot.querySelectorAll('.hb, .hbs').length") == "0");
    CHECK(view("calendar") && says(of("calendar", ".gc-empty") + "?.textContent", "No calendar is signed in.") && core.ask("grab agenda agenda-calendar-none") == "ok");
    CHECK(js(seen("calendar", "button.close")) == "false" && js(seen("calendar", ".head")) == "false" && list());
    CHECK(view("todo") && says(of("tasks", ".empty") + "?.textContent", "No task list is signed in.") && js(seen("tasks", "button.close")) == "false");
    CHECK(view("notes") && says(of("keep", ".empty") + "?.textContent", "Her notes cannot be read in this car yet.") && says(count("tasks", ".empty"), "undefined"));
    CHECK(view("other") && says(large + " === null", "true") && view("notes") && says(of("keep", ".empty") + "?.textContent", "Her notes cannot be read in this car yet.") && list());
    std::puts("PASS AG-06 its views, her calendar, to-do list and notes, open as the top bar says, one at a time, and no button of the page's; with nothing behind them each says so");

    const auto date = today.toString("yyyy-MM-dd").toUtf8();
    CHECK(write(file, signedIn + "{\"for\":\"calendar_read\",\"ev\":\"calendar\",\"calendar\":\"Family\",\"events\":[{\"date\":\"" + date + "\",\"time\":\"09:00\",\"end\":\"10:30\",\"title\":\"Dentist <i>Dr</i>\"},{\"date\":\"" + date +
                          "\",\"all_day\":true,\"title\":\"Holiday\"}]}\n"
                          "{\"for\":\"tasks_read\",\"ev\":\"tasks\",\"list\":\"a\",\"lists\":[{\"id\":\"a\",\"title\":\"Home\"},{\"id\":\"b\",\"title\":\"Work\"}],\"items\":[{\"id\":\"1\",\"title\":\"Call the bank\",\"due\":\"" + date + "\"}]}\n"
                          "{\"for\":\"task_done\",\"ev\":\"tasks\",\"list\":\"a\",\"lists\":[],\"items\":[]}\n"
                          "{\"for\":\"notes_read\",\"ev\":\"notes\",\"words\":\"\",\"items\":[{\"id\":\"7\",\"text\":\"The spare key is with Ann\",\"at\":\"" + date + "\"}]}\n") && says("ivx.state.account", "signedIn"));
    CHECK(view("calendar") && says(count("calendar", ".gc-ev"), "1") && js(of("calendar", ".gc-tt") + ".textContent") == "Dentist <i>Dr</i>" && js(of("calendar", ".gc-chip") + ".textContent") == "Holiday");
    CHECK(js(count("calendar", ".gc-dh")) == "7" && js(seen("calendar", "a.open")) == "false" && core.ask("grab agenda agenda-calendar") == "ok");
    CHECK(js(of("calendar", ".gc") + ".getBoundingClientRect().bottom <= innerHeight && document.documentElement.scrollWidth <= innerWidth") == "true");
    const auto styled = [&](const char* panel, const char* what, const char* how) { return "getComputedStyle(" + of(panel, what) + ")." + how; };
    for (const char* mode : {"day", "night"}) {
        CHECK(core.ask(QString("mode ") + mode) == "ok" && says(styled("calendar", ".gc-sheet", "backgroundColor") + " === ground()", "true"));
        for (const char* words : {".gc-dn", ".gc-h", ".gc-period", ".gc-nav", ".gc-today"}) CHECK(js("ratio(" + styled("calendar", words, "color") + ", ground())").toDouble() >= 4.5);
        CHECK(js(styled("calendar", "select", "backgroundRepeat")).startsWith("no-repeat") && core.ask(QString("grab agenda agenda-calendar-") + mode) == "ok");
    }
    CHECK(press(of("calendar", ".gc-chip")) && says(of("calendar", ".gc-dtitle") + "?.textContent", "Holiday") && press(of("calendar", ".gc-x")) && says(count("calendar", ".gc-detail"), "0"));
    CHECK(press(of("calendar", "select")) && press("document.querySelector('ivx-choice').shadowRoot.querySelectorAll('button')[2]") && says(count("calendar", ".gc-month .gc-chip"), "1") && core.ask("grab agenda agenda-month") == "ok");
    CHECK(js(seen("calendar", ".gc-add")) == "false" && core.ask("parked yes") == "ok" && says(seen("calendar", ".gc-add"), "true") && press(of("calendar", ".gc-add")) && says(seen("calendar", ".gc-form"), "true"));
    CHECK(core.ask("parked no") == "ok" && says(count("calendar", ".gc-form"), "0") && js(seen("calendar", ".gc-add")) == "false" && list());
    std::puts("PASS AG-10 the calendar is in the palette of the mode, and the arrow of its choice is one arrow");
    std::puts("PASS AG-07 her calendar: a week, a month chosen from the list, an event opened; + only while the car is parked");

    CHECK(view("todo") && says(of("tasks", ".what") + "?.textContent", "Call the bank") && js(of("tasks", ".title") + ".textContent") == "Home" && js(seen("tasks", "input")) == "false");
    // On the page's own ground, one frame: the panel brings no picture and no ground of its own, the list it stands for is away, and each row is a card.
    const auto bare = [&](const char* panel) {
        const QString none = "rgba(0, 0, 0, 0)";
        return says(styled(panel, ".bg", "display"), "none") && says(styled(panel, "ha-card", "backgroundColor"), none) && says("getComputedStyle(document.querySelector('main')).visibility", "hidden") &&
               says("['#nina-expand', '#nina-expand .box'].map(e => getComputedStyle(document.querySelector(e)).backgroundColor).join('|')", none + "|" + none) &&
               js(styled(panel, ".item", "borderTopWidth")) == "1px" && js(styled(panel, ".item", "textShadow")) == "none";
    };
    CHECK(bare("tasks") && core.ask("mode day") == "ok" && core.ask("grab agenda agenda-tasks-day") == "ok" && core.ask("mode night") == "ok");
    CHECK(core.ask("grab agenda agenda-tasks") == "ok" && press(of("tasks", ".tick")) && says(of("tasks", ".empty") + "?.textContent", "Nothing to do."));
    QFile asked(file + ".asked");
    CHECK(asked.open(QIODevice::ReadOnly) && asked.readAll().contains("task_done") && list());
    CHECK(view("notes") && says(of("keep", ".what") + "?.textContent", "The spare key is with Ann") && bare("keep") && core.ask("grab agenda agenda-notes") == "ok");
    CHECK(core.ask("mode day") == "ok" && core.ask("grab agenda agenda-notes-day") == "ok" && core.ask("mode night") == "ok");
    std::puts("PASS AG-11 the to-do list and the notes stand on the page's own ground, one frame, each row a card");
    CHECK(rig.kill(mine) && says("ivx.available", "true") && says(of("keep", ".what") + "?.textContent", "The spare key is with Ann") && list());
    // Not ticked in this car: said, and the list is there again by itself; asked anew, not remembered.
    const auto no = [&](const QByteArray& tick) {
        return write(file, signedIn + "{\"for\":\"tasks_read\",\"ev\":\"tasks\",\"list\":\"a\",\"lists\":[{\"id\":\"a\",\"title\":\"Home\"}],\"items\":[{\"id\":\"1\",\"title\":\"Call the bank\"}]}\n" + tick) &&
               says("ivx.state.account", "signedIn") && view("todo") && says(of("tasks", ".what") + "?.textContent", "Call the bank") && press(of("tasks", ".tick"));
    };
    const auto back = [&] {
        return says(of("tasks", ".what") + "?.textContent", "Call the bank") && says(count("tasks", ".item.done"), "0") && list();
    };
    CHECK(no("{\"for\":\"task_done\",\"ev\":\"tasks\",\"error\":\"Tasks cannot be ticked in this car yet.\"}\n") &&
          says(of("tasks", ".empty") + "?.textContent", "Tasks cannot be ticked in this car yet.") && back());
    const QString hers = "Tasks cannot be added or ticked in this car yet.";  // as her core refuses it: by the answer
    CHECK(no("{\"for\":\"task_done\",\"refused\":\"" + hers.toUtf8() + "\"}\n") && says(of("tasks", ".empty") + "?.textContent", hers) && back());
    CHECK(no("") && says(of("tasks", ".empty") + "?.textContent", "the task could not be ticked") && back());
    std::puts("PASS AG-08 her tasks: one is ticked, and she hears it; her notes, also after her process was killed");
    CHECK(write(file, many) && says("ivx.state.more", "3"));

    CHECK(rig.kill(mine) && says(rows + "?.length", "12") && rig.show(mine, "card") && says(rows + "?.length", "3"));
    QTest::qWait(500);  // drawn, for the picture
    CHECK(core.ask("grab agenda agenda-home") == "ok");
    CHECK(write(file, nobody + one(Timer, QDateTime::currentSecsSinceEpoch() + 245, "Tea")) && line("1 coming") && write(file, nobody) && line("no calendar signed in"));
    CHECK(write(file, signedIn) && line("nothing coming") && says(inner + "?.textContent", "") && js(account) == "");
    std::puts("PASS AG-05 her process is killed: the list is there again; on Home the next three, or one line");

    // A small card on Home, its line and no page under it: with much memory the pages' process is a new one, and the line stays.
    CHECK(core.ask("close agenda") == "gone" && rig.show(mine, "card") && core.ask("size agenda 465 55") == "ok" && says("ivx.available", "true"));
    const auto process = Rig::renderers();
    const auto words = core.ask("text agenda agenda.line");
    js("(globalThis.eaten = Array.from({length: 16}, () => new Float64Array(1 << 20).fill(1)), 1)");
    CHECK(process.size() == 1 && rig.wait([&] { const auto now = Rig::renderers(); return now.size() == 1 && now != process; }, 15000));
    CHECK(says("ivx.available", "true") && !words.isEmpty() && rig.wait([&] { return core.ask("text agenda agenda.line") == words; }));
    std::puts("PASS AG-09 a small card on Home counts as nobody looking: its process is a new one, its line the same");
    // In the left window, where two fingers bring it (system-ui, UI-PR-16): the same page, not cut at the side.
    CHECK(write(file, many) && rig.show(mine, "pane") && core.ask("size agenda 455 400") == "ok" && says(rows + "?.length", "12") && says("innerWidth < 455", "true"));
    CHECK(says("document.documentElement.scrollWidth <= innerWidth", "true"));
    for (const char* mode : {"day", "night"}) {
        CHECK(core.ask(QString("mode ") + mode) == "ok");
        QTest::qWait(500);
        CHECK(core.ask(QString("grab agenda agenda-pane-") + mode) == "ok");
    }
    std::puts("PASS AG-12 in the left window it is the same page, as wide as that window");
    CHECK(rig.supervisor->end());
    return 0;
}
