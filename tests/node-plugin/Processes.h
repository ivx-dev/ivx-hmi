#pragma once

// The processes that a plugin's node lives among, each to be started and killed by a test.
#include "../audiod/Fixture.h"
#include <QFileInfo>
#include <csignal>

struct Child {
    QProcess process;
    QByteArray seen, logged;  // logged: the standard error of one that is started with `log`, still shown
    Child(const QString& program, const QStringList& args, const QStringList& env = {}, bool log = false) {
        QObject::connect(&process, &QProcess::readyReadStandardOutput, &process, [this] { seen += process.readAllStandardOutput(); });
        QObject::connect(&process, &QProcess::readyReadStandardError, &process, [this] {
            const auto more = process.readAllStandardError();
            std::fwrite(more.constData(), 1, size_t(more.size()), stderr);
            logged += more;
        });
        process.setProcessChannelMode(log ? QProcess::SeparateChannels : QProcess::ForwardedErrorChannel);
        process.setEnvironment(QProcess::systemEnvironment() + env);
        process.start(program, args);
    }
    ~Child() { kill(); }
    void kill() {
        process.kill();
        process.waitForFinished();
    }
};

struct Core : Child {
    Core(const QString& program, const QString& root) : Child(program, {root + "/plugins", root + "/services", root + "/her"}, {}, true) {
        if (!comesUp(process, "IVI Core", [this] { return seen.contains("listening"); }, [this] { return logged + seen; })) qFatal("no IVI Core");
    }
    // How often it has said this in its log.
    int logs(const QByteArray& line) const { return int(logged.split('\n').count(line)); }
    QString ask(const QString& command) {
        const auto from = seen.size();
        process.write(command.toUtf8() + "\n");
        if (!QTest::qWaitFor([&] { return seen.indexOf('\n', from) >= 0; }, 10000)) qFatal("IVI Core: %s", qPrintable(command));
        return QString::fromUtf8(seen.mid(from)).section('\n', 0, 0).mid(2);
    }
    QJsonObject see(const QString& name) { return QJsonDocument::fromJson(ask("see " + name).toUtf8()).object(); }
    bool says(const QString& name, const QString& part, const QString& text, int ms = 5000) {
        QString last;
        if (QTest::qWaitFor([&] { return (last = ask("text " + name + " " + part)) == text; }, ms)) return true;
        qCritical() << part << "says" << last << "not" << text << see(name);
        return false;
    }
    bool press(const QString& name, const QString& part) {
        QString last;
        if (QTest::qWaitFor([&] { return (last = ask("press " + name + " " + part)) == "ok"; }, 5000)) return true;
        qCritical() << part << last << see(name);
        return false;
    }
};

// The process that runs this program; 0: none, or more than one.
inline int pidOf(const QString& program) {
    int found = 0;
    for (const auto& p : QDir("/proc").entryList({"[0-9]*"}, QDir::Dirs))
        if (QFileInfo("/proc/" + p + "/exe").symLinkTarget() == program) {
            if (found) return 0;
            found = p.toInt();
        }
    return found;
}

// Theia's supervisor's manifest: what one entry of a plugin is, and a group of them.
inline QJsonObject worker(const char* name, const QStringList& command, const QJsonObject& env, const QJsonObject& more = {{"mem_limit_bytes", 1 << 30}}) {
    QJsonObject out{{"name", name}, {"type", "worker"}, {"restart", "permanent"}, {"shutdown", 1000},
                    {"start_cmd", QJsonArray::fromStringList(command)}, {"env", env}};
    for (const auto& key : more.keys()) out[key] = more[key];
    return out;
}
inline QJsonObject tree(const char* name, const QJsonArray& children) {
    return QJsonObject{{"name", name}, {"strategy", "one_for_one"}, {"max_restarts", 9}, {"max_seconds", 5}, {"children", children}};
}
struct Supervisor : Child {
    Supervisor(const QString& program, const QString& root) : Child(program, {}, {"THEIA_SUPERVISOR_MANIFEST=" + root + "/executor.json",
                                                                               "THEIA_INSTALL_DIR=" + root, "THEIA_ROOT_DIR=" + root}, true) {}
    bool end() {
        process.terminate();
        return process.waitForFinished(10000) && process.exitCode() == 0;
    }
};
