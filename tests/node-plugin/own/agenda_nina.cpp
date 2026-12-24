// The Agenda with her own node, all real but her language model (scripts/with-nina agenda): her timers are its list, and its
// buttons open Live's panels, which say what this car does not have.
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    CHECK(rig.withNina());
    auto& mine = rig.plugin("agenda");
    CHECK(rig.start() && !Rig::pid(mine) && rig.show(mine, "full"));
    if (rig.driven()) return 0;
    const auto js = [&](const QString& what) { return rig.core->ask("page agenda " + what); };
    const auto says = [&](const QString& what, const QString& want) {
        const bool so = rig.wait([&] { return js(what) == want; }, 15000);
        if (!so) qCritical() << what << js(what) << rig.core->see("agenda");
        return so;
    };
    const auto line = [&](const char* want) { return rig.core->says("agenda", "agenda.line", want); };
    const QString card = "document.querySelector('nina-domain-card')?.shadowRoot", rows = card + "?.querySelectorAll('li')";
    const auto cell = [&](int row, const char* part) { return rows + QString("?.[%1]?.querySelector('.%2')?.textContent").arg(row).arg(part); };
    CHECK(says(card + "?.querySelector('.inner')?.textContent", "Nothing coming in the next two days.") && line("no calendar signed in"));
    std::puts("PASS HA-01 she serves the Agenda where it is installed: nothing is coming, and nobody is signed in");

    const auto press = [&](const QString& what) {
        const bool ok = rig.core->ask("touch agenda " + js("(r => [r.x + r.width / 2, r.y + r.height / 2].join(' '))(" + what + ".getBoundingClientRect())")) == "ok";
        Rig::wait([] { return false; }, 500);
        return ok;
    };
    const auto opens = [&](const char* button, const char* where, const char* words) {
        const auto panel = QString("document.querySelector('#nina-expand nina-%1-card')?.shadowRoot").arg(button);
        const bool said = press(card + QString(".querySelector('.hb.%1')").arg(button)) && says(panel + QString("?.querySelector('%1')?.textContent").arg(where), words);
        return said && press(panel + ".querySelector('button.close')") && says("document.querySelector('#nina-expand') === null", "true");
    };
    CHECK(opens("calendar", ".gc-empty", "No calendar is signed in.") && opens("tasks", ".empty", "No task list is signed in.") &&
          opens("keep", ".empty", "Her notes cannot be read in this car yet."));
    std::puts("PASS HA-02 her calendar, tasks and notes open, she answers, and each says what this car does not have");

    const auto done = [&](const char* said, const char* args) {
        return rig.asked(said, "home_timers", args, "confirmed", "request", {}).second.section("her model was told: ", 1).startsWith(R"({"status":"done")");
    };
    CHECK(done("set a timer for the bread, half an hour", R"({"intent":"SET","minutes":30,"subject":"bread"})"));
    CHECK(done("and seconds for the tea", R"({"intent":"SET","minutes":0.2,"subject":"tea"})"));
    CHECK(says(rows + "?.length", "2") && line("2 coming · no calendar signed in") && js(cell(0, "what")).contains("tea") && js(cell(1, "what")).contains("bread"));
    rig.core->ask("grab agenda nina-agenda-real");  // with TEST_UNDECLARED_OUTPUTS_DIR
    CHECK(says(rows + "?.length", "1") && js(cell(0, "what")).contains("bread"));
    std::puts("PASS HA-03 two timers set by asking her are there by themselves, the next first; the one that rang is gone");

    const auto start = rig.core->see("agenda")["start"].toString();
    const int herself = rig.herPid();
    CHECK(herself && ::kill(herself, SIGKILL) == 0);
    CHECK(rig.wait([&] { const auto s = rig.core->see("agenda"); return s["available"].toBool() && s["start"].toString() != start; }, 30000));
    CHECK(says(rows + "?.length", "1") && js(cell(0, "what")).contains("bread") && opens("calendar", ".gc-empty", "No calendar is signed in."));
    CHECK(done("no bread after all", R"({"intent":"CANCEL","subject":"bread"})") && says(rows + "?.length", "0"));
    std::puts("PASS HA-04 Nina is killed: the list and the panels are there again with her");
    CHECK(rig.supervisor->end());
    return 0;
}
