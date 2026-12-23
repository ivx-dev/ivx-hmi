// What holds for every plugin that is a node, whatever it does (Rig.h has the arguments).
#include "Rig.h"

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
    }

    // The supervisor kills after 1 s (`shutdown`) whom it has to: that would leave it.
    CHECK(rig.supervisor->end() && !Rig::pid(p));
    CHECK(!QFile::exists(rig.root + "/run/" + p.name + "/goes-on"));
    std::puts("PASS PL-07 an orderly end: it goes, and leaves nothing to go on with");
    return 0;
}
