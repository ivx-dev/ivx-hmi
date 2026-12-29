// What Nina did and why, on its card and in its panel; her node is a stand-in (plugins/narration/apps/NarrationPlugin).
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    auto& mine = rig.plugin("narration");
    const auto file = rig.root + "/steps";
    const auto steps = [&](int n) { return write(file, QByteArray::number(n)); };
    mine.env["IVX_NARRATION_STANDIN"] = file;
    CHECK(steps(0) && rig.start() && rig.show(mine, "card"));
    const auto text = [&](const QString& item) { return rig.core->ask("text narration narration." + item); };
    const auto press = [&](const QString& item) { return rig.core->ask("press narration narration." + item) == "ok"; };
    const auto grab = [&](const char* name) { return rig.core->ask(QString("grab narration narration-") + name) == "ok"; };
    const auto rows = [&] { return text("step").count("Web Radio: radio play"); };
    const auto shows = [&](const QString& item, const QString& words) {
        const bool good = Rig::wait([&] { return text(item).contains(words); });
        if (!good) qCritical() << item << text(item);
        return good;
    };

    CHECK(rig.show(mine, "full") && shows("empty", "Nothing yet") && !press("earlier"));
    CHECK(steps(2) && shows("step", "number 2)") && rows() == 2 && !press("earlier"));
    std::puts("PASS NA-01 nothing yet, and then a step comes by itself");

    CHECK(steps(30) && shows("step", "number 30)") && rows() == 12 && !text("step").contains("number 18)") && grab("list"));
    CHECK(press("earlier") && shows("step", "number 7)") && rows() == 24);
    CHECK(press("earlier") && shows("step", "number 1)") && rows() == 30 && !press("earlier"));
    CHECK(steps(32) && shows("step", "number 32)") && rows() == 32);
    std::puts("PASS NA-02 the pages before, to the first step; they stay when a new step comes, and none is there twice");

    CHECK(press("step.320") && shows("what", "number 32)"));
    CHECK(text("why").contains("Nobody asked me to begin a music") && text("why").contains("leave[D=begin,K=music]") && text("why").contains("judge warden"));
    CHECK(text("more").startsWith("3 more") && text("row").contains("Row 320 ") && text("end").contains("for the owner · not done") && grab("step"));
    CHECK(steps(33) && Rig::wait([&] { return rig.core->see("narration")["state"].toObject()["steps"].toArray()[0].toObject()["number"] == 330; }));
    CHECK(text("what").contains("number 32)"));
    CHECK(press("back") && shows("step", "number 33)") && press("step.330") && shows("why", "No rule of hers"));
    CHECK(press("back") && press("step.200") && shows("end", "for the owner · of a later Nina") && press("back"));
    std::puts("PASS NA-03 a step opened: its rules by sentence and name, her log's row; it stays while others come");

    // More steps at once than a page has: those between were not seen here, and the list does not hide that.
    CHECK(steps(60) && shows("step", "number 60)") && rows() == 12 && press("earlier") && shows("step", "number 48)") && rows() == 24);
    CHECK(rig.kill(mine) && shows("step", "number 60)") && rows() == 24);
    CHECK(steps(3) && shows("step", "number 3)") && rows() == 3);
    std::puts("PASS NA-04 a gap or another log begins the list again; a new start of hers does not");

    // A deed in her words of now: neither a tool's name nor a mark of a held value among them.
    CHECK(steps(112) && shows("step", "Navigation: go") && !text("step").contains("[held") && !text("step").contains("navigation go"));
    for (const char* mode : {"day", "night"}) {
        CHECK(rig.core->ask(QString("mode ") + mode) == "ok" && rig.show(mine, "full"));
        Rig::wait([] { return false; }, 500);
        CHECK(grab(qPrintable(QString("words-") + mode)));
    }
    std::puts("PASS NA-05 a deed as she words it");
    CHECK(rig.supervisor->end());
    return 0;
}
