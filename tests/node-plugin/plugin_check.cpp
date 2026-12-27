// What holds for every plugin that is a node, whatever it does (Rig.h has the arguments).
#include "Rig.h"

// What plugin.yaml declares in `settings`, as a panel sets it. 0, or the line that failed.
int settings(Rig& rig, const Plugin& p) {
    if (p.manifest.settings.isEmpty()) return 0;
    const auto call = [&](const char* operation, const QJsonObject& arguments = {}) {
        const auto said = rig.core->ask("call " + p.name + " " + operation + " " + QJsonDocument(arguments).toJson(QJsonDocument::Compact));
        const auto reply = QJsonDocument::fromJson(said.toUtf8()).object();
        if (reply.isEmpty()) qCritical() << operation << arguments << said;
        return reply;
    };
    const auto values = [&] {
        QJsonObject out;
        const auto all = call("settings")["settings"].toObject();
        for (const auto& key : all.keys()) out[key] = all[key].toObject()["value"];
        return out;
    };
#define HOLDS(condition) do { if (!(condition)) { qCritical() << #condition; return __LINE__; } } while (false)
    const auto first = call("settings")["settings"].toObject();
    QStringList declared;
    for (const auto& one : p.manifest.settings) declared << one.toObject()["key"].toString();
    declared.sort();
    HOLDS(first.keys() == declared);

    QJsonObject defaults, other;
    for (const auto& key : first.keys()) defaults[key] = first[key].toObject()["default"];
    for (const auto& key : first.keys()) {
        const auto is = first[key].toObject();
        const auto kind = is["kind"].toString();
        if (kind == "number") other[key] = is["default"] == is["max"] ? is["min"] : is["max"];
        if (kind == "toggle") other[key] = !is["default"].toBool();
        if (kind == "choice")
            for (const auto& option : is["options"].toArray())
                if (option != is["default"]) other[key] = option;
        if (kind == "text") other[key] = "x";
        if (kind == "url") other[key] = "https://a.example/x";
        // A value that it cannot take: the answer says whose, and nothing changes.
        QJsonValue bad = kind == "url" ? QJsonValue("a.example") : kind == "text" ? QJsonValue("a\nb") : QJsonValue("none");
        if (kind == "number") bad = is["max"].toDouble() + 1;
        const auto refused = call("settings_set", {{key, bad}});
        HOLDS(refused["done"] == false && refused["wrong"] == key && values() == defaults);
    }
    HOLDS(call("settings_set", {{"no_such_setting", 1}})["wrong"] == "no_such_setting" && values() == defaults);

    const auto revision = rig.core->see(p.name)["revision"].toInteger();
    HOLDS(call("settings_set", other)["done"] == true && values() == other);
    HOLDS(rig.wait([&] { return rig.core->see(p.name)["revision"].toInteger() > revision; }));
    HOLDS(rig.kill(p) && values() == other);
    // One alone: the others stay as they were.
    const auto one = declared.front();
    other[one] = defaults[one];
    HOLDS(call("settings_set", {{one, defaults[one]}})["done"] == true && values() == other);
    const auto file = rig.root + "/state/" + p.name + "/settings";
    HOLDS(QFile::exists(file) && write(file, "broken") && rig.kill(p) && values() == defaults);
    HOLDS(QFile::exists(file + ".unreadable"));
#undef HOLDS
    std::printf("PASS PL-08 its settings (%s): set from the view, there after a crash, refused by name, and a broken file stops nothing\n",
                qPrintable(declared.join(", ")));
    return 0;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    CHECK(rig.plugins.size() == 1);
    const auto& p = rig.plugins.front();
    const auto kinds = Rig::kinds(p);

    CHECK(rig.start());
    QFile limits(QString("/proc/%1/limits").arg(Rig::pid(p)));
    CHECK(limits.open(QIODevice::ReadOnly) && limits.readAll().simplified().contains("Max address space " + QByteArray::number(Rig::MemoryLimit)));
    std::printf("PASS PL-01 %s: the supervisor starts it, within the memory it may have\n", qPrintable(p.name));

    // No plugin under test reaches the machine's own system bus: its process has the test's own, with nothing on it
    QFile environ(QString("/proc/%1/environ").arg(Rig::pid(p)));
    CHECK(environ.open(QIODevice::ReadOnly) && environ.readAll().split('\0').contains(("DBUS_SYSTEM_BUS_ADDRESS=" + rig.systemBus).toUtf8()));
    std::puts("PASS PL-10 its system bus is the test's own, with nothing on it: never the machine's");

    for (const auto& kind : kinds) CHECK(rig.show(p, kind));
    std::printf("PASS PL-02 it attaches to IVI Core, and its state is in each view: %s\n", qPrintable(kinds.join(", ")));

    if (rig.withNina()) {
        CHECK(rig.attached(1) && rig.prompted(p));
        std::printf("her log: %s\n", qPrintable(rig.log("plugin_attach").last()));
        std::puts("PASS PN-01 it attaches to Nina; its part of her prompt is the installed folder's");
    }

    auto times = rig.withNina() ? rig.log("plugin_attach").size() : 0;
    CHECK(rig.kill(p));
    std::puts("PASS PL-03 killed: another process comes, and the view shows its state");
    if (rig.withNina()) {
        CHECK(rig.wait([&] { return !rig.log("plugin_unloaded").isEmpty(); }) && rig.attached(times + 1));
        std::puts("PASS PN-02 Nina let go of the killed one and has the new one");
    }
    CHECK(rig.kill(p, SIGSTOP));
    std::puts("PASS PL-04 it hangs: the supervisor sets another in its place");

    const auto life = rig.life(p);
    rig.core->kill();
    QTest::qWait(1500);
    CHECK(Rig::pid(p) == life.pid && rig.startCore());
    for (const auto& kind : kinds) CHECK(rig.show(p, kind));
    CHECK(rig.life(p).pid == life.pid && rig.life(p).start == life.start);
    std::puts("PASS PL-05 IVI Core is killed: the plugin goes on, and the new Core shows it");

    const auto closed = rig.core->ask("close " + p.name);
    if (closed != "gone") qCritical() << closed;
    CHECK(closed == "gone" && Rig::pid(p) == life.pid && rig.show(p, kinds.front()));
    std::puts("PASS PL-06 its view is unloaded, its library with it, and loaded again");

    if (rig.withNina()) {
        const int herself = rig.herPid();
        times = rig.log("plugin_attach").size();
        CHECK(herself && ::kill(herself, SIGKILL) == 0);
        CHECK(rig.wait([&] { return rig.herPid() && rig.herPid() != herself; }, 20000) && rig.attached(times + 1));
        CHECK(Rig::pid(p) == life.pid && rig.available(p));
        std::puts("PASS PN-03 Nina is killed: the plugin goes on and attaches to the new one");

        // What is installed for her becomes a newer Nina's, and hers again. She reads it at each attach.
        QFile tools(rig.root + "/plugins/" + p.name + "/nina/tools.yaml");
        CHECK(tools.setPermissions(tools.permissions() | QFile::WriteOwner) && tools.open(QIODevice::ReadWrite));
        const auto as = tools.readAll();
        const auto becomes = [&](const QByteArray& text) { return tools.resize(0) && tools.seek(0) && tools.write(text) == text.size() && tools.flush(); };
        const auto no = [&] { return rig.core->ask("nina " + p.name); };
        CHECK(as.startsWith("form: 2") && no().isEmpty());
        CHECK(becomes("form: 3" + as.mid(7)) && rig.kill(p) && rig.wait([&] { return !no().isEmpty(); }));
        std::printf("on the Plugins card: %s\n", qPrintable(no()));
        CHECK(rig.available(p));
        CHECK(becomes(as) && rig.wait([&] { return no().isEmpty(); }, 12000));
        std::puts("PASS PN-04 Nina does not take it: IVI Core knows why, and it works by touch; and when she does again");
    }

    if (const int line = settings(rig, p)) {
        qCritical() << "Failed at" << line;
        return 1;
    }

    // The supervisor kills after 1 s (`shutdown`) whom it has to: that would leave it.
    CHECK(rig.supervisor->end() && !Rig::pid(p));
    CHECK(!QFile::exists(rig.root + "/run/" + p.name + "/goes-on"));
    std::puts("PASS PL-07 an orderly end: it goes, and leaves nothing to go on with");

    // At a car's start the shell may be there before the supervisor, who gives the views their groups.
    const auto here = [&] { return rig.core->see(p.name)["available"].toBool(); };
    CHECK(rig.startCore() && rig.core->ask("show " + p.name + " " + Rig::kinds(p).first()) == "ok");
    QTest::qWait(5000);
    CHECK(!here());
    rig.startSupervisor();
    CHECK(rig.available(p));
    std::puts("PASS PL-08 the supervisor comes 5 s after the shell: the view hears its plugin");
    CHECK(rig.supervisor->end() && Rig::wait([&] { return !here(); }));
    rig.startSupervisor();
    CHECK(rig.available(p) && rig.supervisor->end());
    std::puts("PASS PL-09 the supervisor is started anew while the shell stays: the view hears it again");
    return 0;
}
