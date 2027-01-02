// The Wi-Fi (plugins/wifi): its process and its page in IVI Core, with a stand-in connman on the test's own system bus (wifi_standin.py, the
// last argument). The pictures at 960 x 338, day and night. Every network and password is invented.
#include "Rig.h"

#include <QDirIterator>
#include <QProcess>

namespace {

constexpr const char* Right = "Office-Pa55word";
constexpr const char* Wrong = "Wrong-Pa55word";

QProcessEnvironment plain() {   // the host's programs, without Qt's libraries
    QProcessEnvironment env;
    env.insert("PATH", "/usr/bin:/bin");
    env.insert("LC_ALL", "C.UTF-8");
    return env;
}

// One call by gdbus: what it printed, its errors too.
QString gdbus(const QStringList& args) {
    QProcess p;
    p.setProcessEnvironment(plain());
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start("/usr/bin/gdbus", args);
    p.waitForFinished(8000);
    return QString::fromUtf8(p.readAll()).trimmed();
}

}  // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig::need(argc > 6 && QString(argv[argc - 1]).endsWith("standin.py"), "the stand-in's script is the last argument");
    const QString standin = QFileInfo(argv[argc - 1]).canonicalFilePath();
    Rig rig(argc - 1, argv);
    auto& wifi = rig.plugin("wifi");
    CHECK(rig.start() && rig.show(wifi, "full"));
    auto& core = rig.core;
    const auto state = [&] { return core->see("wifi")["state"].toObject(); };
    const auto says = [&](const char* key, const QString& word, int ms = 8000) {
        if (Rig::wait([&] { return state()[key].toString() == word; }, ms)) return true;
        qCritical() << key << "is not" << word << state();
        return false;
    };
    const auto network = [&](const QString& name) {
        for (const auto& one : state()["networks"].toArray())
            if (one.toObject()["name"] == name) return one.toObject();
        return QJsonObject{};
    };
    const auto id = [&](const QString& name) { return network(name)["network"].toString(); };
    const auto shown = [&](const char* item) { return core->ask(QString("text wifi ") + item) != "nothing" && core->ask(QString("press wifi ") + item) != "nothing"; };
    const auto call = [&](const char* operation, const QJsonObject& with) {
        return QJsonDocument::fromJson(core->ask(QString("call wifi %1 %2").arg(operation, QString::fromUtf8(QJsonDocument(with).toJson(QJsonDocument::Compact)))).toUtf8()).object();
    };
    const auto connect = [&](const QString& name, const QString& password = {}) { return call("connect", {{"network", id(name)}, {"password", password}}); };
    const auto picture = [&](const QString& name) {
        bool taken = core->ask("size wifi 960 338") == "ok";
        for (const QString& look : {QString("day"), QString("night")}) {
            taken = core->ask("mode " + look) == "ok" && taken;
            QTest::qWait(300);
            const auto said = core->ask("grab wifi wifi-" + name + "-" + look);
            if (said != "ok") qCritical() << "grab:" << look << name << said;
            taken = said == "ok" && taken;
        }
        return taken;
    };

    // Before connman is there
    CHECK(says("status", "no_service") && says("headline", "Wi-Fi does not answer"));
    QProcess connman;
    connman.setProcessEnvironment(plain());
    connman.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connman.start("/usr/bin/python3", {"-I", standin, rig.systemBus});
    QByteArray heard;
    CHECK(Rig::wait([&] { connman.waitForReadyRead(100); heard += connman.readAllStandardOutput(); return heard.contains("ready"); }, 10000));
    const auto bus = [&](const QStringList& rest) { return gdbus(QStringList{"call", "--address", rig.systemBus} + rest); };
    const auto doing = [&](const QString& word) {
        QString said = bus({"--dest", "org.ivx.test.Connman", "--object-path", "/org/ivx/test/Connman", "--method", "org.ivx.test.Connman.Do", word});
        return said.startsWith("('") ? said.mid(2, said.size() - 5) : said;
    };
    CHECK(says("status", "on") && says("headline", "Not connected"));
    CHECK(Rig::wait([&] { return state()["networks"].toArray().size() == 7; }));   // the one that hides its name is not listed
    CHECK(state()["networks"].toArray()[0].toObject()["name"] == "Office" && network("Office")["security"] == "password" && network("Office")["bars"] == 4);
    CHECK(network("Corner Cafe")["security"] == "open" && network("Library Staff")["security"] == "enterprise" && network("Old Printer")["security"] == "wep");
    CHECK(network("Workshop")["known"] == true && network("Workshop")["fixed"] == true);
    CHECK(doing("events").contains("agent"));
    std::puts("PASS WF-01 connman away and there: the networks, strongest first, and what each is; its agent is registered");

    CHECK(call("scan", {})["done"] == true && Rig::wait([&] { return !id("Newcomer").isEmpty(); }) && says("connected", ""));
    CHECK(connect("Library Staff")["problem"] == "not_usable" && connect("Old Printer")["problem"] == "not_usable");
    CHECK(connect("Office")["problem"] == "needs_password" && connect("Office", "short")["problem"] == "password_length");
    CHECK(doing("events") == "scan");
    std::puts("PASS WF-02 look again; what cannot be used or has no fitting password is refused and connman is not asked");

    CHECK(picture("list"));
    // The page: a press on a locked one, the password typed, Connect
    CHECK(core->ask("parked no") == "ok" && core->press("wifi", "wifi.networks." + id("Office")));
    CHECK(Rig::wait([&] { return core->ask("text wifi wifi.parked") != "nothing"; }) && core->ask("press wifi wifi.join") == "not to be pressed");
    CHECK(core->ask("parked yes") == "ok" && core->press("wifi", "wifi.password.input") && core->ask(QString("type ") + Wrong) == "ok");
    CHECK(picture("typing"));
    CHECK(core->press("wifi", "wifi.show"));
    CHECK(picture("typing-shown"));
    CHECK(core->press("wifi", "wifi.show") && core->press("wifi", "wifi.join"));
    CHECK(says("problem", "wrong_password") && says("problem_name", "Office"));
    CHECK(core->says("wifi", "wifi.problem", "Office: Wrong password"));
    CHECK(doing("events") == "connect office|password wrong for office|remove office");
    CHECK(core->ask("size wifi 960 338") == "ok");
    CHECK(Rig::wait([&] { return core->ask("place wifi wifi.problem").split(',').value(2).toDouble() > 300; }));  // and seen
    CHECK(picture("failed"));
    std::puts("PASS WF-03 a wrong password, typed on the page, is said in words, and connman forgets the network");

    CHECK(doing("slow office") == "ok" && core->press("wifi", "wifi.again") && core->press("wifi", "wifi.password.input") && core->ask(QString("type ") + Right) == "ok");
    CHECK(core->press("wifi", "wifi.join") && says("connecting_name", "Office"));
    CHECK(picture("connecting"));
    CHECK(connect("Office", Right)["problem"] == "busy" && connect("Corner Cafe")["problem"] == "busy");
    CHECK(says("headline", "Connected to Office") && says("connecting", "") && says("problem", ""));
    CHECK(network("Office")["link"] == "online" && network("Office")["known"] == true);
    CHECK(doing("events") == "connect office|password right for office");
    CHECK(picture("connected"));
    std::puts("PASS WF-04 the right password connects; a second press and another network are refused while one runs");

    CHECK(core->press("wifi", "wifi.disconnect") && says("connected", ""));   // it is still the one that is open
    CHECK(doing("events") == "disconnect office");
    CHECK(connect("Office")["done"] == true && says("headline", "Connected to Office"));
    CHECK(doing("events") == "connect office");   // known: connman has the password, and is not given one
    CHECK(connect("Corner Cafe")["done"] == true && says("headline", "Connected to Corner Cafe, no internet"));
    CHECK(core->press("wifi", "wifi.forget"));
    CHECK(Rig::wait([&] { return network("Office")["known"] == false; }));
    CHECK(call("forget", {{"network", id("Workshop")}})["problem"] == "set_with_the_car");
    CHECK(core->press("wifi", "wifi.networks." + id("Workshop")) && core->ask("press wifi wifi.forget") == "not to be pressed" && core->ask("text wifi wifi.fixed") == "Set up with the car");
    doing("events");
    std::puts("PASS WF-05 disconnect, a known one again without a password, forget; one set with the car has no Forget");

    CHECK(connect("Attic", Right)["done"] == true && says("problem", "no_address") && says("problem_name", "Attic"));
    CHECK(connect("Lift Shaft", Right)["done"] == true && says("problem_name", "Lift Shaft") && says("problem", "out_of_reach"));
    CHECK(doing("events").contains("disconnect attic"));
    std::puts("PASS WF-06 no address and out of reach, each said");

    CHECK(call("join", {{"name", "Nowhere"}, {"password", ""}})["problem"] == "not_found");
    CHECK(call("join", {{"name", "Nowhere"}, {"password", Right}})["done"] == true && says("problem_name", "Nowhere") && says("problem", "out_of_reach"));
    CHECK(core->press("wifi", "wifi.other") && core->press("wifi", "wifi.name.input") && core->ask("type Back") == "ok");
    CHECK(core->press("wifi", "wifi.password.input") && core->ask(QString("type ") + Right) == "ok");
    CHECK(Rig::wait([&] { return core->ask("text wifi wifi.ask") == "Other network"; }));
    CHECK(picture("other"));
    CHECK(core->press("wifi", "wifi.cancel"));
    CHECK(call("join", {{"name", "Back Office"}, {"password", Right}})["done"] == true && says("headline", "Connected to Back Office"));
    doing("events");
    std::puts("PASS WF-07 a network that hides its name, by its name and password; one that is not there");

    CHECK(doing("slow office") == "ok" && connect("Office", Right)["done"] == true);
    CHECK(Rig::wait([&] { return doing("state office") == "association"; }) && call("disconnect", {{"network", id("Office")}})["done"] == true);
    CHECK(says("connecting", "") && says("problem", ""));
    std::puts("PASS WF-08 an attempt is stopped by the person, and no failure is said of it");

    // The agent answers connman, and for the network that is being joined, and once
    CHECK(doing("ask office").endsWith("Canceled") && doing("ask corner").endsWith("Canceled"));
    const auto agent = doing("agent").split(' ');
    CHECK(agent.size() == 2);
    CHECK(connect("Office", Right)["done"] == true);
    const auto others = bus({"--dest", agent[0], "--object-path", agent[1], "--method", "net.connman.Agent.RequestInput",
                             "/net/connman/service/wifi_office", "{'Passphrase': <{'Requirement': <'mandatory'>}>}"});
    CHECK(others.contains("Canceled") && !others.contains(Right));
    CHECK(says("headline", "Connected to Office") && doing("ask office").endsWith("Canceled"));
    std::puts("PASS WF-09 the agent refuses a network nobody asked for, anybody but connman, and a second question");

    CHECK(core->press("wifi", "wifi.power") && says("status", "off") && says("headline", "Wi-Fi is off"));
    CHECK(connect("Office")["problem"] == "out_of_reach" || connect("Office")["problem"] == "unavailable");
    CHECK(picture("off"));
    CHECK(core->press("wifi", "wifi.power") && says("status", "on") && Rig::wait([&] { return !id("Office").isEmpty(); }));
    std::puts("PASS WF-10 Wi-Fi off and on by the switch");

    CHECK(doing("slow office") == "ok" && connect("Office")["done"] == true && doing("gone") == "ok");
    CHECK(says("status", "no_service") && says("problem", "unavailable") && says("connecting", ""));
    CHECK(doing("back") == "ok" && says("status", "on") && Rig::wait([&] { return !id("Corner Cafe").isEmpty(); }));
    CHECK(doing("events").endsWith("agent") && connect("Corner Cafe")["done"] == true && says("connected", "Corner Cafe"));
    std::puts("PASS WF-11 connman gone during an attempt and back: said, its agent registered again, and it connects");

    // Settings, System: the subject that says which network is in use and opens this page
    CHECK(rig.show(rig.plugin("settings"), "settings") && core->ask("size settings 960 338") == "ok");
    const auto js = [&](const QString& what) { return core->ask("page settings " + what); };
    const auto page = [&](const QString& what, const QString& want) {
        if (Rig::wait([&] { return js(what) == want; }, 20000)) return true;
        qCritical() << what << js(what) << "and not" << want;
        return false;
    };
    const QString subject = "document.querySelector('#subjects button[aria-label=\"Wi-Fi\"]')";
    CHECK(page("typeof ivx", "object") && core->ask("view settings system") == "ok" && page("!!" + subject, "true"));
    CHECK(js("[...document.querySelectorAll('#subjects button')].map(b => b.getAttribute('aria-label')).join()") == "Appearance,Wi-Fi,Software");
    CHECK(js("(" + subject + ".click(), 'ok')") == "ok");
    CHECK(page("document.querySelector('#card .said').textContent", "Connected to Corner Cafe, no internet"));
    QTest::qWait(500);
    CHECK(core->ask("grab settings settings-wifi") == "ok");
    CHECK(js("(document.querySelector('#card .btn.go').click(), 'ok')") == "ok" && Rig::wait([&] { return core->ask("configured") == "wifi networks"; }));
    std::puts("PASS WF-13 Settings, System, Wi-Fi: the network in use, and a button that opens its page");

    // No password anywhere: not in the state, in what a plugin or IVI Core said, or in a file
    const auto all = core->ask("see wifi").toUtf8() + core->seen + core->logged + rig.supervisor->seen + rig.supervisor->logged;
    CHECK(!all.contains("Pa55word"));
    QDirIterator files(rig.root, QDir::Files, QDirIterator::Subdirectories);
    int looked = 0;
    while (files.hasNext()) {
        QFile f(files.next());
        if (!f.open(QIODevice::ReadOnly)) continue;
        ++looked;
        const auto text = f.readAll();
        if (text.contains("Pa55word")) qCritical() << "a password is in" << f.fileName();
        CHECK(!text.contains("Pa55word"));
    }
    CHECK(looked > 0);
    std::printf("PASS WF-12 no password in the state, in %d bytes of the programs' output, or in %d files of the run\n", int(all.size()), looked);
    connman.kill();
    connman.waitForFinished();
    return 0;
}
