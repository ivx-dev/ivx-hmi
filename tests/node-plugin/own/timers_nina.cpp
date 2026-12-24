// Her timers' card with her own node, all real but her language model (scripts/with-nina timers): a timer is set by asking her.
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    CHECK(rig.withNina());
    auto& mine = rig.plugin("timers");
    CHECK(rig.start() && !Rig::pid(mine) && rig.show(mine, "full"));
    if (rig.driven()) return 0;
    const auto js = [&](const QString& what) { return rig.core->ask("page timers " + what); };
    const auto says = [&](const QString& what, const QString& want) {
        const bool so = rig.wait([&] { return js(what) == want; }, 15000);
        if (!so) qCritical() << what << js(what) << rig.core->see("timers");
        return so;
    };
    const QString rows = "document.querySelector('nina-domain-card')?.shadowRoot?.querySelectorAll('.vl.timers li')";
    const auto cell = [&](int row, const char* part) { return rows + QString("?.[%1]?.querySelector('.%2')?.textContent").arg(row).arg(part); };
    CHECK(says(rows + "?.length", "0") && rig.core->says("timers", "timers.line", "none running"));
    const auto done = [&](const char* line, const char* args) {  // her own tool: no plugin is judged or called, as nina-car-try looks for
        const auto said = rig.asked(line, "home_timers", args, "confirmed", "request", {}).second;
        const auto told = said.section("her model was told: ", 1).section('\n', 0, 0);
        std::printf("--- \"%s\": %s\n", line, qPrintable(told));
        return told.startsWith(R"({"status":"done")");
    };
    std::puts("PASS HT-01 she serves the card where it is installed: none is running");

    CHECK(done("set a timer for the bread, half an hour", R"({"intent":"SET","minutes":30,"subject":"bread"})"));
    CHECK(done("and seconds for the tea", R"({"intent":"SET","minutes":0.2,"subject":"tea"})"));
    CHECK(says(rows + "?.length", "2") && rig.core->says("timers", "timers.line", "2 set"));
    std::printf("the card: %s %s, %s %s\n", qPrintable(js(cell(0, "what"))), qPrintable(js(cell(0, "left"))), qPrintable(js(cell(1, "what"))), qPrintable(js(cell(1, "left"))));
    CHECK(js(cell(0, "what")).contains("tea") && js(cell(0, "left")).startsWith("0:") && js(cell(1, "what")).contains("bread") && js(cell(1, "left")).startsWith("29:"));
    std::puts("PASS HT-02 two set by asking her are there by themselves, the next to ring first");

    CHECK(says(rows + "?.length", "1") && js(cell(0, "what")).contains("bread"));
    std::puts("PASS HT-03 the tea's time is over: it is gone from the card");

    const auto start = rig.core->see("timers")["start"].toString();
    const int herself = rig.herPid();
    CHECK(herself && ::kill(herself, SIGKILL) == 0);
    CHECK(rig.wait([&] { const auto s = rig.core->see("timers"); return s["available"].toBool() && s["start"].toString() != start; }, 30000));
    CHECK(says(rows + "?.length", "1") && js(cell(0, "what")).contains("bread"));
    CHECK(done("no bread after all", R"({"intent":"CANCEL","subject":"bread"})") && says(rows + "?.length", "0"));
    std::puts("PASS HT-04 Nina is killed: what still runs is there again with her, and cancelled by asking her");
    CHECK(rig.supervisor->end());
    return 0;
}
