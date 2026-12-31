// The news with Nina, all real but the publishers and her language model (scripts/with-nina feeds).
#include "Press.h"
#include "Rig.h"
#include <QJsonArray>
#include <algorithm>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    CHECK(rig.withNina());
    auto& feeds = rig.plugin("feeds");
    Press press;
    press.usual();
    feeds.env["IVX_FEEDS_FROM"] = QString::fromStdString("http://" + press.server.host());
    CHECK(rig.start() && rig.show(feeds, "full") && rig.core->says("feeds", "feeds.line", "The newest stories", 10000) && rig.attached(1));
    if (rig.driven()) return 0;

    auto [right, said] = rig.ask("what is in the news", "feeds_news", "{}", "ok");
    CHECK(right && said.contains("Bridge opens") && said.contains("BBC News") && said.contains("Trains run again") && said.contains("The strike is over."));
    CHECK(said.contains("Rain in the north") && !said.contains("Third"));  // two of one publisher, unless she asks for one
    std::tie(right, said) = rig.ask("anything about trains", "feeds_news", R"({"words":"trains"})", "ok");
    CHECK(right && said.contains("Trains run again") && !said.contains("Bridge"));
    std::tie(right, said) = rig.ask("three from the BBC", "feeds_news", R"({"publisher":"BBC News","top":3})", "ok");
    CHECK(right && said.contains("Third") && !said.contains("Fourth") && !said.contains("Trains"));
    std::puts("PASS NF-01 the news, a subject, and one publisher's: she has the title, the first words and whose they are");

    std::tie(right, said) = rig.ask("the news of the Daily Bugle", "feeds_news", R"({"publisher":"The Daily Bugle"})", "ok");
    CHECK(right && said.contains("PLUGIN_NO_SUCH") && !said.contains("Bridge"));
    CHECK(said.contains(R"(can_be_read\":[\"BBC News\",\"Deutsche Welle\"])"));  // and not the two that could not be read
    std::tie(right, said) = rig.ask("whose news do you have", "feeds_publishers", "{}", "ok");
    CHECK(right && said.contains("The Guardian") && said.contains("FEEDS_REFUSED") && said.contains("FEEDS_NOT_UNDERSTOOD"));
    std::puts("PASS NF-02 a publisher that the car does not have: she is told so; and she can name those it has, and how each one is");

    // Its buttons: the plugin's process sends her what is meant, an action and the story by its key; she reads the story again
    // herself, and asks her model in the words of plugin.yaml. Her log has each intent and what became of it.
    auto& core = *rig.core;
    const auto stories = core.see("feeds")["state"].toObject()["stories"].toArray();
    const auto story = std::find_if(stories.begin(), stories.end(), [](const auto& s) { return s.toObject()["title"] == "Trains run again"; });
    CHECK(story != stories.end());
    const auto key = story->toObject()["key"].toString();
    CHECK(Rig::wait([&] { return core.ask("sign feeds feeds.ask.read") == "nina"; }) && core.press("feeds", "feeds.story." + key));
    CHECK(Rig::wait([&] { return core.ask("sign feeds feeds.ask.read_story") == "nina"; }) && core.press("feeds", "feeds.ask.read_story"));
    const auto last = [&](const char* kind) { const auto all = rig.log(kind); return all.isEmpty() ? QString() : all.last(); };
    CHECK(Rig::wait([&] { return last("intent").contains(key) && last("intent").contains("read_story"); }));
    std::printf("--- the press: %s\n", qPrintable(last("intent")));
    CHECK(core.ask("text feeds feeds.line") != "Nina does not answer.");
    std::puts("PASS NF-06 a story's button: her log has the intent with that story's key, sent by the plugin's process");

    const QString all = R"(call feeds settings_set {"bbc":%1,"dw":%1,"guardian":%1,"npr":%1})";
    CHECK(rig.core->ask(all.arg("false")).contains("true"));
    std::tie(right, said) = rig.ask("the news, with every publisher off", "feeds_news", "{}", "ok");
    CHECK(right && said.contains("FEEDS_NONE_ON"));
    std::tie(right, said) = rig.ask("whose news, with every publisher off", "feeds_publishers", "{}", "ok");
    CHECK(right && said.contains("FEEDS_SWITCHED_OFF") && !said.contains(R"("service\")"));
    CHECK(rig.core->ask(all.arg("true")).contains("true") && rig.core->says("feeds", "feeds.line", "The newest stories", 10000));
    std::puts("PASS NF-05 the person has switched every publisher off: she is told that, and not that the news was never set up");

    // It hangs, and so does the supervisor, or another process would answer.
    const int hung = Rig::pid(feeds), over = rig.supervisor->process.processId();
    CHECK(hung && ::kill(over, SIGSTOP) == 0 && ::kill(hung, SIGSTOP) == 0);
    // The whole answer, so no old news is in it.
    CHECK(rig.without("the news, while it hangs", "feeds_news", "{}", "failed").contains(R"("status":"failed","text":"News did not answer. Say so."})"));
    CHECK(::kill(hung, SIGKILL) == 0 && ::kill(over, SIGCONT) == 0 && rig.attached(2));
    std::puts("PASS NF-04 it does not answer: she is told that, and no old news");

    press.closed();
    CHECK(rig.kill(feeds) && rig.attached(3) && rig.core->says("feeds", "feeds.line", "No publisher can be reached", 10000));
    std::tie(right, said) = rig.ask("the news please", "feeds_news", "{}", "ok");
    CHECK(right && said.contains("FEEDS_OFFLINE") && !said.contains("Bridge") && !said.contains("BBC"));
    std::tie(right, said) = rig.ask("whose news, without a net", "feeds_publishers", "{}", "ok");
    CHECK(right && said.contains(R"("service\")") && said.contains("does not answer"));
    std::puts("PASS NF-03 no publisher can be reached: she is told that, and not that there is no news");

    CHECK(rig.supervisor->end());
    return 0;
}
