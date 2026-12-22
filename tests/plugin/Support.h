#pragma once

// What the plugin tests share: installing a plugin and driving the fake host.
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QtCore/qtestsupport_core.h>

#define CHECK(condition) do { if (!(condition)) { \
    qCritical() << "Failed at" << __LINE__ << #condition; return 1; \
} } while (false)

inline bool write(const QString& path, const QByteArray& text) {
    QDir().mkpath(QFileInfo(path).path());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(text) == text.size();
}

inline QByteArray manifest(const QByteArray& name, const QByteArray& qml, const QByteArray& more = {}) {
    return "name: " + name + "\ntargets: [ivx]\n" + more +
           "module: {routes: [/ui/state, /ui/play, /ui/stations], limits: {call_ms: 300}}\n"
           "view:\n  title: Test radio\n  library: view.so\n  qml: " + qml + "\n  icon: radio\n  order: 20\n"
           "  presentations: [{id: full, kind: full}, {id: card, kind: card, region: media}]\n"
           "  ui: [/ui/play, /ui/stations]\n";
}

inline bool install(const QString& root, const QString& name, const QString& library, const QByteArray& text) {
#if defined(__aarch64__)
    const QString machine = "aarch64";
#else
    const QString machine = "x86_64";
#endif
    return write(root + "/" + name + "/plugin.yaml", text) && QDir().mkpath(root + "/" + name + "/view/" + machine) &&
           QFile::copy(library, root + "/" + name + "/view/" + machine + "/view.so");
}

struct Host {
    const QString program, socket;
    QByteArray seen;  // requests, one per line
    std::unique_ptr<QProcess> process;

    Host(const QString& program, const QString& socket) : program(program), socket(socket) {
        QDir().mkpath(QFileInfo(socket).path());
    }
    bool start(const QByteArray& state) {
        process = std::make_unique<QProcess>();
        process->setProcessChannelMode(QProcess::ForwardedErrorChannel);
        seen.clear();
        QObject::connect(process.get(), &QProcess::readyReadStandardOutput, process.get(),
                         [this] { seen += process->readAllStandardOutput(); });
        process->start(program, {socket});
        if (!QTest::qWaitFor([this] { return seen.contains("listening"); }, 10000)) return false;
        tell("state " + state);
        return true;
    }
    void tell(const QByteArray& command) {  // returns when it is carried out
        const int before = count("done\n");
        process->write(command + "\n");
        if (!QTest::qWaitFor([&] { return count("done\n") > before; }, 5000)) qFatal("fake host: %s", command.constData());
    }
    void kill() {
        process->kill();
        process->waitForFinished();
    }
    int count(const QByteArray& request) const { return int(seen.count(request)); }
};

inline QByteArray state(const char* start, int revision, const char* what) {
    return QString(R"({"start":"%1","revision":%2,"state":"%3"})").arg(start).arg(revision).arg(what).toUtf8();
}
