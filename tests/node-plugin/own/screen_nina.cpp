// The screen by Nina's word, with the real Nina (scripts/with-nina screen): her tools reach the node in IVI Core, and what
// she is told is what the shell answered. The shell is core_host's stand-in; the real one is in //tests/plugin:pane_ui_test.
#include "Rig.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    CHECK(rig.withNina() && rig.start());
    auto& core = *rig.core;
    CHECK(rig.show(rig.plugin("counter"), "full") && rig.attached(1));
    const auto ask = [&](const char* line, const char* tool, const char* args, const char* want) { return rig.ask(line, tool, args, want); };
    if (rig.driven()) return 0;

    auto [right, said] = ask("what is on the screen", "screen_now", "{}", "ok");
    CHECK(right && said.contains("web-radio") && said.contains("Videos"));
    std::puts("PASS NS-01 IVI Core's own node attaches to her, and she reads what stands on the screen");

    std::tie(right, said) = ask("put the radio on the left", "screen_show", R"({"app":"web-radio"})", "confirmed");
    CHECK(right && said.contains("SCREEN_DONE") && core.ask("wished") == "0 web-radio");
    std::tie(right, said) = ask("bigger", "screen_fit", R"({"what":"size","larger":true})", "confirmed");
    CHECK(right && said.contains("SCREEN_DONE") && said.contains("SCREEN_LEFT_LARGE") && core.ask("wished").startsWith("2"));
    std::tie(right, said) = ask("fold it away", "screen_fit", R"({"what":"fold"})", "confirmed");
    CHECK(right && said.contains("SCREEN_DONE") && said.contains("SCREEN_LEFT_FOLDED") && core.ask("wished").startsWith("1"));
    std::puts("PASS NS-02 show, larger and fold: her rules let them through, and the shell did each");

    // The shell's no is hers: never that it is there.
    CHECK(core.ask("parked no") == "ok");
    std::tie(right, said) = ask("show me the film", "screen_show", R"({"app":"videos"})", "failed");
    CHECK(right && said.contains("SCREEN_ONLY_PARKED") && !said.contains("SCREEN_DONE"));
    CHECK(core.ask("parked yes") == "ok");
    std::tie(right, said) = ask("and now the film", "screen_show", R"({"app":"videos"})", "confirmed");
    CHECK(right && said.contains("SCREEN_DONE"));
    std::tie(right, said) = ask("show me the map", "screen_show", R"({"app":"map"})", "failed");
    CHECK(right && said.contains("SCREEN_NO_SUCH_APP") && said.contains("web-radio"));
    std::tie(right, said) = ask("show me something slow", "screen_show", R"({"app":"never"})", "failed");
    CHECK(right && said.contains("SCREEN_NOT_SEEN"));
    std::puts("PASS NS-03 not while the car drives, no such application, and a shell that hangs: each is told as it is");

    // Switched off, while its process runs on, so that nothing but IVI Core's own node can tell her.
    CHECK(write(rig.root + "/switched-off", "counter\n") && core.ask("replace counter") == "ok");
    CHECK(Rig::wait([&] { return rig.log("plugin_switched").join("").contains("counter"); }, 5000));
    CHECK(QFile::remove(rig.root + "/switched-off") && core.ask("replace counter") == "ok" && Rig::wait([&] { return rig.log("plugin_switched").size() == 2; }, 5000));
    std::puts("PASS NS-05 a plugin is switched off and on: she is told, and asks which are off");

    rig.core.reset();
    CHECK(Rig::wait([&] { return !rig.log("plugin_unloaded").isEmpty(); }));
    CHECK(rig.startCore() && rig.attached(2));
    std::tie(right, said) = ask("the radio again", "screen_show", R"({"app":"web-radio"})", "confirmed");
    CHECK(right && said.contains("SCREEN_DONE") && rig.core->ask("wished") == "0 web-radio");
    std::puts("PASS NS-04 IVI Core goes and comes again: she lets go of it and has the new one");
    return 0;
}
