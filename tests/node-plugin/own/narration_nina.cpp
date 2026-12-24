// The card of what Nina did and why with her own node, all real but her language model (scripts/with-nina narration):
// test-air is beside it, so that there is something to ask.
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    CHECK(rig.withNina());
    auto& mine = rig.plugin("narration");
    auto& air = rig.plugin("test-air");
    CHECK(rig.start() && !Rig::pid(mine) && rig.show(air, "full") && rig.show(mine, "full") && rig.attached(1));
    if (rig.driven()) return 0;
    const auto steps = [&] { return rig.core->see("narration")["state"].toObject()["steps"].toArray(); };
    const auto dump = [&] { std::printf("the card: %s\n", QJsonDocument(steps()).toJson(QJsonDocument::Indented).constData()); };
    const auto find = [&](const QString& what, const QString& end) {
        for (const auto& s : steps())
            if (s.toObject()["what"].toString().contains(what) && s.toObject()["end"] == end) return s.toObject();
        return QJsonObject();
    };
    std::puts("PASS HN-01 she serves the card where it is installed, and it attaches to IVI Core");

    CHECK(rig.ask("make it 23 degrees for the driver", "air_set", R"({"zone":"driver","celsius":23})", "confirmed").first);
    const bool came = Rig::wait([&] { return !find("driver", "sent").isEmpty() && !find("what became of it", "done").isEmpty(); });
    dump();
    CHECK(came);
    const auto sent = find("driver", "sent");
    CHECK(sent["who"] == "owner" && !sent["why"].toArray().isEmpty() && !sent["why"].toArray()[0].toObject()["rule"].toString().isEmpty());
    QStringList rules;
    for (const auto& why : sent["why"].toArray()) rules << why.toObject()["rule"].toString();
    CHECK(rules.size() == 2 && rules[0] == "judge steward" && rules[1].startsWith("admit["));  // whoever judged it, and then her own
    const auto number = QString::number(sent["number"].toInteger());
    CHECK(rig.core->ask("press narration narration.step." + number) == "ok");
    CHECK(rig.core->ask("text narration narration.row").contains("Row " + number + " "));
    std::printf("opened: %s\n", qPrintable(rig.core->ask("text narration narration.why")));
    std::puts("PASS HN-02 a deed is there by itself: for whom, how it ended, and the rule of hers for it");

    const auto last = steps()[0].toObject()["number"].toInteger();
    const auto start = rig.core->see("narration")["start"].toString();
    const int herself = rig.herPid();
    CHECK(herself && ::kill(herself, SIGKILL) == 0);
    CHECK(rig.wait([&] { const auto s = rig.core->see("narration"); return s["available"].toBool() && s["start"].toString() != start; }, 30000));
    bool kept = false;
    for (const auto& s : steps()) kept = kept || s.toObject()["number"].toInteger() == last;
    if (!kept) dump();
    CHECK(kept);
    std::puts("PASS HN-03 Nina is killed: the card is there again with her, and the steps from before");
    CHECK(rig.supervisor->end());
    return 0;
}
