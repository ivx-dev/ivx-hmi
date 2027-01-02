// The web radio with Nina, all real but the sound's source and her language model
// (scripts/with-nina web_radio): what the general check does not know of it.
#include "Rig.h"
#include "FakeMpd.h"
#include <QRegularExpression>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    CHECK(rig.withNina());
    auto& radio = rig.plugin("web-radio");
    const auto wait = [](auto condition, int ms = 10000) { return Rig::wait(condition, ms); };
    const auto log = [&](const QString& kind) { return rig.log(kind); };
    const auto ask = [&](const QString& line, const QString& tool, const QString& args, const QString& want) { return rig.ask(line, tool, args, want); };

    FakeMpd mpd((rig.root + "/mpd").toStdString());
    radio.env["IVX_MPD_SOCKET"] = rig.root + "/mpd";
    CHECK(rig.startAudio());
    auto& audio = *rig.audio;
    audio.tell("play mpd.service");
    CHECK(rig.start());
    auto& core = *rig.core;
    CHECK(rig.show(radio, "card") && core.says("web-radio", "web-radio.line", "ask for a station", 10000) && rig.attached(1));
    if (rig.driven()) return 0;

    // The first sentence of all is about nothing that plays: its rules say no, and the radio is not asked.
    const QJsonValue revision = core.see("web-radio")["revision"];
    auto [right, said] = ask("stop the radio", "radio_work", R"({"what":"stop"})", "refused");
    CHECK(right && log("plugin_call").isEmpty() && core.see("web-radio")["revision"] == revision);
    std::tie(right, said) = ask("another station", "radio_next", "{}", "refused");
    CHECK(right && log("plugin_call").isEmpty() && core.see("web-radio")["revision"] == revision);
    std::puts("PASS NR-02 stop and next while quiet: refused by the radio's rules, and no call reaches the radio");

    // A name that she made up: she is told what there is, and nothing is started.
    std::tie(right, said) = ask("play some rock", "radio_work", R"({"what":"play","station":"Rock standard"})", "failed");
    CHECK(right && said.contains("RADIO_NO_SUCH_STATION") && !mpd.playing);
    for (const char* id : {"groove-salad", "drone-zone", "secret-agent", "radio-paradise", "swiss-jazz"}) CHECK(said.contains(id));
    std::puts("PASS NR-06 a station that does not exist: the answer has those that do");

    std::tie(right, said) = ask("play Radio Paradise", "radio_work", R"({"what":"play","station":"Radio Paradise"})", "confirmed");
    CHECK(right && said.contains(R"("status":"sent")"));
    // By the radio's word that it changed, while she still waits with her answer or after it: without it she looks by herself, 12 s later.
    const auto settled = QRegularExpression("(\\d+) ms  package-carry-(?:soon|later)").match(said);
    CHECK(settled.hasMatch() && settled.captured(1).toInt() < 6000);
    CHECK(mpd.playing && mpd.heard().find("radioparadise") != std::string::npos && audio.heard("mpd.service", 1));
    CHECK(core.says("web-radio", "web-radio.line", "Radio Paradise"));
    // The turn is the radio's own: so the radio is what the car takes the sound from.
    audio.tell("call 60000");
    CHECK(core.says("web-radio", "web-radio.line", "Paused by the car · Radio Paradise") && !mpd.playing);
    audio.tell("end");
    CHECK(core.says("web-radio", "web-radio.line", "Radio Paradise") && mpd.playing);
    std::puts("PASS NR-03 play: Director, rules, call, sent, confirmed by the radio's event; the view has the same station, the radio has the turn");

    // The supervisor is held while she is asked: a radio that is away for good, and not for the 0.2 s it takes.
    const int old = Rig::pid(radio);
    CHECK(old && ::kill(rig.supervisor->process.processId(), SIGSTOP) == 0 && ::kill(old, SIGKILL) == 0);
    CHECK(wait([&] { return !log("plugin_unloaded").isEmpty(); }));
    const auto calls = log("plugin_call").size();
    std::tie(right, said) = ask("put Groove Salad on", "radio_work", R"({"what":"play","station":"SomaFM Groove Salad"})", "refused");
    CHECK(right && said.contains("is not running at the moment") && log("plugin_call").size() == calls);
    mpd.forget();
    CHECK(::kill(rig.supervisor->process.processId(), SIGCONT) == 0);
    CHECK(wait([&] { return Rig::pid(radio) && Rig::pid(radio) != old; }) && rig.attached(2));
    CHECK(wait([&] { return mpd.heard().find("radioparadise") != std::string::npos; }) && core.says("web-radio", "web-radio.line", "Radio Paradise") && mpd.playing);
    std::tie(right, said) = ask("what plays now", "radio_now", "{}", "ok");
    CHECK(right && said.contains("RADIO_PLAYING") && said.contains("Radio Paradise"));
    std::tie(right, said) = ask("now Groove Salad please", "radio_work", R"({"what":"play","station":"SomaFM Groove Salad"})", "confirmed");
    CHECK(right && core.says("web-radio", "web-radio.line", "SomaFM Groove Salad"));
    std::puts("PASS NR-04 the radio is killed while it plays: she says it is not running; it comes back, attaches to both, plays again by itself, and she uses it");

    const int playing = Rig::pid(radio), herself = rig.herPid();
    const auto before = core.see("web-radio");
    mpd.forget();
    CHECK(herself && ::kill(herself, SIGKILL) == 0);
    CHECK(wait([&] { return rig.herPid() && rig.herPid() != herself; }, 20000) && rig.attached(3));
    CHECK(mpd.playing && Rig::pid(radio) == playing && core.see("web-radio") == before && mpd.heard().find("stop") == std::string::npos);
    std::tie(right, said) = ask("what is on", "radio_now", "{}", "ok");
    CHECK(right && said.contains("RADIO_PLAYING") && said.contains("SomaFM Groove Salad"));
    std::puts("PASS NR-05 Nina is killed while it plays: the sound goes on, she attaches again and knows what plays");

    std::tie(right, said) = ask("another station", "radio_next", "{}", "confirmed");
    CHECK(right && core.says("web-radio", "web-radio.line", "SomaFM Drone Zone") && mpd.playing);
    std::puts("PASS NR-07 next while it plays: the station after it, confirmed");

    // The car takes the sound for a call and gives it back: it is still what the person had her play.
    std::tie(right, said) = ask("play Radio Paradise", "radio_work", R"({"what":"play","station":"Radio Paradise"})", "confirmed");
    CHECK(right);
    QTest::qWait(1500);  // she has read the state after it
    const auto told = log("package-going").size();
    audio.tell("call 60000");
    CHECK(core.says("web-radio", "web-radio.line", "Paused by the car · Radio Paradise") && !mpd.playing);
    QTest::qWait(1500);
    audio.tell("end");
    CHECK(core.says("web-radio", "web-radio.line", "Radio Paradise") && mpd.playing);
    CHECK(core.ask(R"(call web-radio play {"station": "swiss-jazz"})").contains("true") && core.says("web-radio", "web-radio.line", "Radio Swiss Jazz") && mpd.playing);
    QTest::qWait(1500);
    for (const auto& row : log("package-going").mid(told)) qCritical() << "told of the call:" << qPrintable(row);
    CHECK(log("package-going").size() == told);
    std::tie(right, said) = rig.ask("stop that", "radio_work", R"({"what":"stop"})", "confirmed", "withdrawal");
    CHECK(right && core.says("web-radio", "web-radio.line", "ask for a station") && !mpd.playing);
    std::puts("PASS NR-08 a call pauses what she played, and a finger takes another station: for her it goes on, and 'stop that' after it finds her deed");

    CHECK(rig.supervisor->end());
    return 0;
}
