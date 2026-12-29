// A plugin exchanged while IVI Core runs, whole: its real view by Theia's loader, its process under the supervisor, and the installer's
// own command, ivx-plugins (ivx-docs IVX-HMI-LIVE). The last argument is that command.
#include "Rig.h"
#include <QRegularExpression>
#include <algorithm>
#include <vector>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    CHECK(argc > 2);
    const auto command = QFileInfo(argv[argc - 1]).canonicalFilePath();
    Rig rig(argc - 1, argv);
    auto& counter = rig.plugin("counter");
    auto& air = rig.plugin("test-air");
    const auto plugins = [&](const QString& what, const QString& name) {
        Child child(command, {what, name}, {"LD_LIBRARY_PATH="}, false);
        Rig::need(child.process.waitForFinished(15000), "ivx-plugins does not end");  // its reason is in the test's log
        return child.process.exitCode();
    };
    const auto mapped = [&](const char* part) {
        QFile maps(QString("/proc/%1/maps").arg(rig.core->process.processId()));
        return maps.open(QIODevice::ReadOnly) && maps.readAll().contains(part);
    };
    CHECK(plugins("replace", "counter") == 1);  // nobody is there
    CHECK(rig.start() && rig.show(counter, "full") && rig.show(air, "full"));
    const auto pid = rig.core->process.processId(), process = qint64(Rig::pid(counter));
    CHECK(mapped("/counter/view/"));

    CHECK(plugins("replace", "counter") == 0 && rig.show(counter, "full") && Rig::pid(counter) == process);
    CHECK(rig.core->process.processId() == pid && rig.core->see("test-air")["available"].toBool());
    std::puts("PASS LV-01 the command exchanges it: its view is there anew, its process and the other plugin run on");

    CHECK(plugins("add", "counter") == 1 && plugins("remove", "nobody") == 1 && plugins("replace", "nobody") == 1 && plugins("install", "counter") == 2);
    std::puts("PASS LV-02 what cannot be is refused, with the reason");

    CHECK(plugins("remove", "counter") == 0 && !mapped("/counter/view/") && rig.core->ask("show counter full") != "ok");
    CHECK(plugins("add", "counter") == 0 && rig.show(counter, "full"));
    std::puts("PASS LV-03 taken out, nothing of its library is mapped; put back beside the process that ran on, it is shown");

    // Switched off by the updater: it is written down, and then told; so again when its next version is laid.
    CHECK(write(rig.root + "/switched-off", "counter\n") && plugins("replace", "counter") == 0 && !mapped("/counter/view/") && rig.core->ask("show counter full") != "ok");
    CHECK(plugins("replace", "counter") == 0 && plugins("add", "counter") == 0 && !mapped("/counter/view/") && rig.core->ask("show counter full") != "ok");
    CHECK(QFile::remove(rig.root + "/switched-off") && plugins("replace", "counter") == 0 && rig.show(counter, "full") && Rig::pid(counter) == process);
    std::puts("PASS LV-08 switched off it is let go and not taken again until it is switched on; then it is shown, in the same IVI Core");

    // As a new plugin comes: its process runs first, and IVI Core does not know it yet.
    const int old = Rig::pid(counter);
    CHECK(plugins("remove", "counter") == 0 && old && ::kill(old, SIGKILL) == 0 && Rig::wait([&] { const int now = Rig::pid(counter); return now && now != old; }));
    QTest::qWait(1000);
    CHECK(plugins("add", "counter") == 0 && rig.core->ask("show counter full") == "ok");
    CHECK(Rig::wait([&] { return rig.core->see("counter")["available"].toBool(); }, 15000));
    std::puts("PASS LV-06 added after its process has begun, it is there as soon as that asks again");

    // A folder that says another version than its library has QML of: it does not come up, and the command says so.
    const auto yaml = rig.root + "/plugins/counter/plugin.yaml", view = QFileInfo(counter.manifest.library).path();
    QFile file(yaml);
    CHECK(file.open(QIODevice::ReadOnly));
    const auto good = file.readAll();
    const auto other = QByteArray(good).replace("version: " + counter.manifest.version.toUtf8(), "version: 9.9.9");
    CHECK(other != good && QDir().rename(view, QFileInfo(view).path() + "/9.9.9") && write(yaml, other) && plugins("replace", "counter") == 1);
    CHECK(QDir().rename(QFileInfo(view).path() + "/9.9.9", view) && write(yaml, good) && plugins("replace", "counter") == 0 && rig.show(counter, "full"));
    std::puts("PASS LV-04 a version that does not come up fails the command, and the former one laid again is taken");

    rig.core->logged.clear();
    for (int n = 0; n < 20; ++n) CHECK(plugins("replace", "counter") == 0 && (n % 2 || rig.show(counter, "full")));  // shown, and not
    CHECK(rig.show(counter, "full") && rig.core->process.processId() == pid);
    std::vector<int> held;      // IVI Core's node answers nobody else meanwhile
    static const QRegularExpression line("plugin counter: replace, ([0-9]+) ms");
    for (auto all = line.globalMatch(QString::fromUtf8(rig.core->logged)); all.hasNext();) held.push_back(all.next().captured(1).toInt());
    CHECK(held.size() == 20);
    std::sort(held.begin(), held.end());
    std::printf("its node's thread was held for %d ms in the middle, %d ms at most\n", held[10], held[19]);
    CHECK(held[19] < 1000);
    std::puts("PASS LV-05 twenty in a row, and IVI Core is the same process");

    // One whose view keeps a library in the process (view.restart): told apart from any other refusal, and as it was.
    CHECK(write(yaml, QByteArray(good).replace("\nview:\n", "\nview:\n  restart: true\n")) && plugins("replace", "counter") == 0 && rig.show(counter, "full"));
    CHECK(plugins("replace", "counter") == 3 && plugins("remove", "counter") == 3 && plugins("add", "counter") == 1 && rig.show(counter, "full"));
    std::puts("PASS LV-07 one that changes only with a new start of the System UI is told by a number of its own");
    return 0;
}
