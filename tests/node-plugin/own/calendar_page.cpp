// Nina's calendar as a page: Nina Live's own card, unchanged, over a node that stands in for hers. All else is real: Theia,
// IVI Core, the engine.
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    auto& mine = rig.plugin("calendar");
    const auto file = rig.root + "/calendar";
    mine.env["IVX_CALENDAR_STANDIN"] = file;
    const auto today = QDate::currentDate();
    const auto one = [](const QDate& on, const char* from, const char* to, const char* what, const char* where = "") {
        const bool all = !*from;
        return QString(R"({"date":"%1",%2"title":"%3","where":"%4"})").arg(on.toString("yyyy-MM-dd"), all ? QString("\"all_day\":true,") : QString(R"("time":"%1","end":"%2",)").arg(from, to), what, where).toUtf8();
    };
    const QByteArray two = "[" + one(today, "09:00", "10:30", "Dentist <i>Dr</i>", "High Street 1") + "," + one(today, "", "", "Holiday") + "]";
    CHECK(write(file, "The calendar does not answer.") && rig.start() && rig.show(mine, "full"));
    auto& core = *rig.core;
    const auto js = [&](const QString& what) { return core.ask("page calendar " + what); };
    const auto says = [&](const QString& what, const QString& want) {
        const bool so = rig.wait([&] { return js(what) == want; }, 15000);
        if (!so) qCritical() << what << js(what);
        return so;
    };
    const QString in = "document.querySelector('nina-calendar-card')?.shadowRoot";
    const auto count = [&](const char* of) { return in + QString("?.querySelectorAll('%1').length").arg(of); };
    const auto text = [&](const char* of) { return in + QString("?.querySelector('%1')?.textContent").arg(of); };
    const auto seen = [&](const char* of) { return in + QString("?.querySelector('%1')?.checkVisibility() ?? false").arg(of); };
    const auto press = [&](const QString& of) {
        const auto at = js("(r => [r.x + r.width / 2, r.y + r.height / 2].join(' '))(" + of + ".getBoundingClientRect())");
        const bool ok = core.ask("touch calendar " + at) == "ok";
        rig.wait([] { return false; }, 500);
        return ok;
    };
    const auto one_ = [&](const char* of) { return in + QString(".querySelector('%1')").arg(of); };
    CHECK(says(text(".gc-empty"), "Her panel is not reachable."));
    std::puts("PASS CA-01 her no is said, and the card does not wait for ever");

    CHECK(write(file, two) && press(one_(".gc-today")) && says(count(".gc-ev"), "1") && says(text(".gc-ev .gc-tt"), "Dentist <i>Dr</i>, High Street 1"));
    CHECK(js(count(".gc-dh")) == "7" && js(text(".gc-chip")) == "Holiday" && js(count(".gc-dh.today")) == "1" && core.says("calendar", "calendar.line", "Family"));
    CHECK(js("document.documentElement.scrollWidth <= innerWidth && document.documentElement.scrollHeight <= innerHeight") == "true");
    CHECK(js(seen(".head")) == "false" && js(count("a[href]")) == "1" && core.ask("grab calendar calendar-week") == "ok");
    std::puts("PASS CA-02 a week: her events in their places, in the panel's size");

    CHECK(press(one_(".gc-chip")) && says(text(".gc-detail .gc-dtitle"), "Holiday") && press(one_(".gc-x")) && says(count(".gc-detail"), "0"));
    CHECK(press(one_("select")) && js("document.querySelector('ivx-choice') !== null") == "true");
    CHECK(press("document.querySelector('ivx-choice').shadowRoot.querySelectorAll('button')[2]") && says(count(".gc-month .gc-chip"), "1") && js(count(".gc-mi")) == "1");
    CHECK(core.ask("grab calendar calendar-month") == "ok");
    const auto month = js(text(".gc-period"));
    CHECK(press(one_(".gc-nav[data-dir=\"1\"]")) && rig.wait([&] { return js(text(".gc-period")) != month; }) && press(one_(".gc-today")) && says(text(".gc-period"), month));
    std::puts("PASS CA-03 an event opened, the month chosen from the list, a month on and back, by touch");

    CHECK(js(seen(".gc-add")) == "false" && core.ask("parked yes") == "ok" && says(seen(".gc-add"), "true"));
    CHECK(press(one_(".gc-add")) && says(seen(".gc-form"), "true"));
    CHECK(core.ask("parked no") == "ok" && says(count(".gc-form"), "0") && js(seen(".gc-add")) == "false");
    CHECK(core.ask("parked yes") == "ok" && says(seen(".gc-add"), "true") && press(one_(".gc-add")));
    js("(f => (f.title.value = 'Tea', f.date.value = '" + today.toString("yyyy-MM-dd") + "', f.start.value = '15:00', f.end.value = '16:00', f.requestSubmit(), 1))(" + one_(".gc-form") + ")");
    CHECK(says(count(".gc-mi"), "2") && js(in + ".querySelectorAll('.gc-mi')[1].textContent").contains("Tea"));
    std::puts("PASS CA-04 + is there while the car is parked, and is gone with its form when it drives; an event is added");

    CHECK(rig.kill(mine) && says(count(".gc-mi"), "1"));
    std::puts("PASS CA-05 her process is killed: the days are asked for again");
    CHECK(rig.supervisor->end());
    return 0;
}
