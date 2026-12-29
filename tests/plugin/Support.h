#pragma once

// What the plugin tests share: installing a plugin, as a node of its own.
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

// How long a process may take to be up. No test measures it, and a busy machine takes its time: this only ends a wait for
// what will never be. Below the minute that a small test has, so that the test itself says what is missing.
inline constexpr int StartLimit = 45000;

// Waits until `there`, which this process brings about once it is up. False, with the last of what it `said`, as soon as
// the process has ended, or after StartLimit.
inline bool comesUp(const QProcess& process, const char* what, auto there, auto said) {
    if (QTest::qWaitFor([&] { return there() || process.state() == QProcess::NotRunning; }, StartLimit) && there()) return true;
    const auto how = process.state() != QProcess::NotRunning ? QString("not up after %1 s, still running").arg(StartLimit / 1000)
                     : process.error() == QProcess::FailedToStart ? "it did not start: " + process.errorString()
                     : QString(process.exitStatus() == QProcess::CrashExit ? "ended by signal %1" : "ended with %1").arg(process.exitCode());
    const QByteArray last = QByteArray(said()).right(2000);
    qCritical().noquote().nospace() << "no " << what << ": " << how << (last.isEmpty() ? "" : "; its last output:\n") << last;
    return false;
}

// A plugin with a view is a node: without an `id` in `more` it gets one of its name's, 100 to 999.
inline QByteArray manifest(const QByteArray& name, const QByteArray& qml, const QByteArray& more = {}) {
    unsigned id = 0;
    for (const char c : name) id = id * 31 + uchar(c);
    const QByteArray own = more.startsWith("id: ") || more.contains("\nid: ") ? QByteArray() : "id: " + QByteArray::number(100 + id % 900) + "\n";
    const QByteArray version = more.startsWith("version: ") || more.contains("\nversion: ") ? QByteArray() : "version: 0.1.0\n";
    return "name: " + name + "\ntargets: [ivx]\n" + own + version + more +
           "view:\n  title: Test radio\n  library: view.so\n  qml: " + qml + "\n  icon: radio\n  order: 20\n"
           "  presentations: [{id: full, kind: full}, {id: card, kind: card}]\n";
}

inline bool install(const QString& root, const QString& name, const QString& library, const QByteArray& text) {
#if defined(__aarch64__)
    const QString machine = "aarch64";
#else
    const QString machine = "x86_64";
#endif
    QString version;  // its library is in its version's folder
    for (const auto& line : text.split('\n')) if (line.startsWith("version: ")) version = line.mid(9).trimmed();
    const auto place = root + "/" + name + "/view/" + machine + "/" + version;
    return write(root + "/" + name + "/plugin.yaml", text) && QDir().mkpath(place) && QFile::copy(library, place + "/view.so");
}
