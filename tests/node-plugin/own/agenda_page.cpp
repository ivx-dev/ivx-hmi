// What is coming, as a page: Nina Live's own list, unchanged, over a node that stands in for Nina's. All else is real: Theia,
// IVI Core, the engine.
#include "Rig.h"

#include <QTimeZone>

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

    CHECK(write(file, silent + one(Event, at(tomorrow, 10), "Dentist")) && says(account, "The calendar does not answer. Its events may be old."));
    CHECK(line("1 coming · the calendar does not answer"));
    QByteArray many = signedIn;
    for (int i = 1; i <= 15; ++i) many += one(Task, at(tomorrow, 0), "One of many");
    CHECK(write(file, many) && says(rows + "?.length", "12") && line("15 coming"));
    std::puts("PASS AG-04 the calendar's silence is said; more than the card holds: their number is still right");

    CHECK(rig.kill(mine) && says(rows + "?.length", "12") && rig.show(mine, "card") && says(rows + "?.length", "3"));
    QTest::qWait(500);  // drawn, for the picture
    CHECK(core.ask("grab agenda agenda-home") == "ok");
    CHECK(write(file, signedIn) && line("nothing coming") && says(inner + "?.textContent", "") && js(account) == "");
    std::puts("PASS AG-05 her process is killed: the list is there again; on Home the next three, or one line");
    CHECK(rig.supervisor->end());
    return 0;
}
