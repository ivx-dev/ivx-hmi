// The news with publishers of the test's own: what the general check (../plugin_check.cpp) does not know of it.
#include "Press.h"
#include "Rig.h"
#include <QColor>
#include <QJsonArray>
#include <cmath>

// WCAG 2's contrast.
static double contrast(const QColor& a, const QColor& b) {
    const auto light = [](const QColor& c) {
        const auto part = [](double v) { return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); };
        return .2126 * part(c.redF()) + .7152 * part(c.greenF()) + .0722 * part(c.blueF());
    };
    const auto [low, high] = std::minmax({light(a), light(b)});
    return (high + .05) / (low + .05);
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    auto& feeds = rig.plugin("feeds");
    Press press;
    press.usual();
    feeds.env["IVX_FEEDS_FROM"] = QString::fromStdString("http://" + press.server.host());
    const auto wait = [](auto condition, int ms = 10000) { return Rig::wait(condition, ms); };
    const auto state = [&] { return rig.core->see("feeds")["state"].toObject(); };
    const auto link = [&](const char* is) { return wait([&] { return state()["link"] == is; }) && state()["active"] == false; };
    const auto readings = [&] {
        QStringList out;
        for (const auto& p : state()["publishers"].toArray()) out << p.toObject()["name"].toString() + ": " + p.toObject()["reading"].toString();
        return out;
    };
    const auto titles = [&] {
        QStringList out;
        for (const auto& s : state()["stories"].toArray()) out << s.toObject()["publisher"].toString() + ": " + s.toObject()["title"].toString();
        return out;
    };

    CHECK(rig.start() && rig.show(feeds, "full") && rig.core->says("feeds", "feeds.line", "The newest stories", 10000));
    const QStringList read = {"BBC News: read", "Deutsche Welle: read", "The Guardian: refused", "NPR: not understood"};
    CHECK(wait([&] { return readings() == read; }));
    CHECK(titles() == (QStringList{"BBC News: Bridge opens", "Deutsche Welle: Trains run again", "BBC News: Rain in the north", "BBC News: Third", "BBC News: Fourth"}));
    std::puts("PASS FE-01 newest first and four of one publisher at most; one that refuses and one that sends no feed take nothing from the others");

    // A story opened by touch; what it says is the publisher's, to the letter.
    auto& core = rig.core;
    const auto key = [&](const QString& title) {
        for (const auto& s : state()["stories"].toArray())
            if (s.toObject()["title"] == title) return "feeds.story." + s.toObject()["key"].toString();
        return QString("none");
    };
    CHECK(core->says("feeds", "feeds.missing", "Could not be read: The Guardian, NPR"));
    CHECK(core->ask("drag feeds " + key("Trains run again") + " 150 0") == "ok" && core->ask("text feeds feeds.title") != "Trains run again");
    CHECK(core->press("feeds", key("Trains run again")) && core->says("feeds", "feeds.title", "Trains run again"));
    CHECK(core->says("feeds", "feeds.summary", "The strike is over.") && core->says("feeds", "feeds.publisher", "Deutsche Welle · 20 min"));
    CHECK(core->press("feeds", "feeds.back") && core->press("feeds", key("Rain in the north")));
    CHECK(core->says("feeds", "feeds.title", "Rain in the north") && core->says("feeds", "feeds.summary", "The publisher gives no more than the title."));
    CHECK(rig.show(feeds, "card") && core->says("feeds", "feeds.line", "BBC News: Bridge opens") && rig.show(feeds, "full"));
    std::puts("PASS FE-05 a story is opened and closed by touch, not by a drag, and says what its publisher wrote and whose it is");

    // It stands on the page's own ground, the palette's, with no picture behind it (the owner, 29 December 2026): each word has the mode's ink,
    // no edge, and reads. `min` is how many texts are there at least.
    const auto inks = [&](const char* kind, const QString& mode, int min) {
        const QColor light("#fdf6e3"), under(mode == "day" ? "#fdf6e3" : "#002b36");
        const auto all = QJsonDocument::fromJson(core->ask("inks feeds").toUtf8()).array();
        double worst = 99;
        QStringList wrong;
        for (const auto& one : all) {
            const auto t = one.toObject();
            const QColor ink(t["ink"].toString()), ground(t["ground"].toString());
            const double reads = contrast(ink, ground);
            worst = std::min(worst, reads);
            if (ink == light || t["outlined"].toBool() || reads < 4.5 || (t["item"] != "feeds.back" && ground != under))
                wrong << QString("%1 \"%2\": %3 on %4: %5").arg(t["item"].toString(), t["words"].toString(), t["ink"].toString(), t["ground"].toString()).arg(reads, 0, 'f', 2);
        }
        qInfo().noquote() << "its words," << kind << mode << all.size() << "texts, the least" << QString::number(worst, 'f', 2);
        for (const auto& w : wrong) qCritical().noquote() << "  " << w;
        return wrong.isEmpty() && all.size() >= min && core->ask("tall feeds feeds.scene.0") == "nothing";
    };
    const auto pictured = [&](const char* kind, const QString& mode) {
        wait([] { return false; }, 300);
        return core->ask(QString("grab feeds feeds-%1-%2").arg(kind, mode)) == "ok";
    };
    bool well = true;
    for (const QString mode : {"night", "day"}) {
        CHECK(core->ask("mode " + mode) == "ok" && rig.show(feeds, "full"));
        if (core->ask("text feeds feeds.title") != "") CHECK(core->press("feeds", "feeds.back"));
        CHECK(pictured("page", mode));
        well &= inks("page", mode, 18);     // its name and line, five stories with a time, a title and a publisher, those not read
        CHECK(core->press("feeds", key("Trains run again")) && core->says("feeds", "feeds.title", "Trains run again") && pictured("story", mode));
        well &= inks("story", mode, 6);
        CHECK(core->press("feeds", "feeds.back") && rig.show(feeds, "settings") && core->says("feeds", "feeds.set.bbc.note", "These four publishers are the demonstration's choice."));
        CHECK(pictured("settings", mode));
        well &= inks("settings", mode, 6);
        CHECK(rig.show(feeds, "card") && core->ask("home 640") != "" && pictured("card", mode));
        well &= inks("card", mode, 2);
    }
    CHECK(well);
    CHECK(core->ask("mode night") == "ok" && rig.show(feeds, "full"));
    std::puts("PASS FE-09 it has no picture behind it; its words are in the mode's ink by day and by night, without an edge, and read");

    // In the left window, where two fingers bring it (system-ui, UI-PR-16): the same page, as wide as that window.
    CHECK(rig.show(feeds, "pane") && core->ask("size feeds 455 400") == "ok");
    for (const QString mode : {"day", "night"}) CHECK(core->ask("mode " + mode) == "ok" && pictured("pane", mode) && inks("pane", mode, 12));
    CHECK(core->press("feeds", key("Trains run again")) && core->says("feeds", "feeds.title", "Trains run again") && core->press("feeds", "feeds.back"));
    std::puts("PASS FE-10 in the left window it is the same page, and a story opens there");

    CHECK(rig.show(feeds, "settings") && core->says("feeds", "feeds.set.bbc.note", "These four publishers are the demonstration's choice."));
    CHECK(core->press("feeds", "feeds.set.dw") && wait([&] { return readings()[1] == "Deutsche Welle: switched off"; }));
    CHECK(core->press("feeds", "feeds.set.dw") && wait([&] { return readings() == read && titles().size() == 5; }) && rig.show(feeds, "full"));
    std::puts("PASS FE-06 a publisher is switched off and on in the settings panel");

    // The one that is open goes with its publisher.
    CHECK(core->press("feeds", key("Bridge opens")) && core->says("feeds", "feeds.title", "Bridge opens"));
    const auto answer = QJsonDocument::fromJson(rig.core->ask(R"(call feeds settings_set {"bbc":false})").toUtf8()).object();
    CHECK(answer["done"] == true && wait([&] { return titles() == QStringList{"Deutsche Welle: Trains run again"}; }) && readings()[0] == "BBC News: switched off");
    CHECK(core->says("feeds", "feeds.title", ""));
    CHECK(rig.kill(feeds) && wait([&] { return titles() == QStringList{"Deutsche Welle: Trains run again"}; }));
    CHECK(rig.core->ask(R"(call feeds settings_set {"bbc":true})").contains("true") && rig.core->says("feeds", "feeds.line", "The newest stories", 10000));
    std::puts("PASS FE-04 a publisher that is switched off is gone at once and after a crash, and comes back when it is switched on");

    const QString all = R"(call feeds settings_set {"bbc":%1,"dw":%1,"guardian":%1,"npr":%1})";
    CHECK(link("well") && core->ask(all.arg("false")).contains("true") && link(""));
    CHECK(core->ask(all.arg("true")).contains("true") && link("well"));
    std::puts("PASS FE-08 the shared stamp: its service is well while one publisher can be read, and nothing is said of it with none chosen");

    // It hangs: the screen says so and keeps what it had, until the supervisor has set another in its place.
    const int hung = Rig::pid(feeds);
    CHECK(hung && ::kill(hung, SIGSTOP) == 0 && core->says("feeds", "feeds.line", "Not answering. This may be old.", 10000));
    CHECK(!titles().isEmpty() && core->says("feeds", "feeds.line", "The newest stories", 20000) && Rig::pid(feeds) != hung);
    std::puts("PASS FE-07 it hangs: the screen says that it does not answer, and the next process brings the news again");

    // An end of the car's net: what was read stays with the process, but a new one has nothing.
    press.closed();
    CHECK(rig.kill(feeds) && rig.core->says("feeds", "feeds.line", "No publisher can be reached", 10000));
    CHECK(titles().isEmpty() && state()["phase"] == "offline" && link("unreachable"));
    CHECK(core->says("feeds", "feeds.empty", "The news comes back by itself when a publisher can be reached."));
    for (const QString mode : {"day", "night"}) CHECK(core->ask("mode " + mode) == "ok" && pictured("empty", mode) && inks("empty", mode, 3));
    std::puts("PASS FE-02 no publisher can be reached: it says so, and shows nothing");

    press.silent = true;
    CHECK(rig.kill(feeds) && rig.core->says("feeds", "feeds.line", "Reading the news…"));
    CHECK(state()["phase"] == "loading" && link("") && rig.available(feeds));
    const int before = Rig::pid(feeds);
    QElapsedTimer end;
    end.start();
    CHECK(before && rig.supervisor->end() && !Rig::pid(feeds) && end.elapsed() < 900);  // the supervisor would kill after 1 s
    std::puts("PASS FE-03 a publisher takes the question and says nothing: the view is answered all the same, and the end does not wait");
    return 0;
}
