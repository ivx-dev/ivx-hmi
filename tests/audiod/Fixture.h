#pragma once

// What the audio port's tests share: installed plugins, the fixture service and a
// client that speaks the port packet by packet.
#include "../plugin/Support.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

// web-radio and jukebox may use mpd, talker its own speech service.
inline bool installAudio(const QString& root) {
#if defined(__aarch64__)
    const QString library = "/view/aarch64/0.1.0/view.so";
#else
    const QString library = "/view/x86_64/0.1.0/view.so";
#endif
    const auto plugin = [&](const QByteArray& name, const QByteArray& service, const QByteArray& role, const QByteArray& id = {}) {
        return write(root + "/plugins/" + name + library, "x") &&
               write(root + "/plugins/" + name + "/plugin.yaml",
                     manifest(name, "V" + name.left(3) + ".View", id + "needs: [ivx-view/1, audio-focus/1]\n"
                              "system: {services: [{name: " + service + ", provided_by: image, audio: {role: " + role + "}}]}\n"));
    };
    const auto service = [&](const QByteArray& name, const QByteArray& unit, const QByteArray& role) {
        return write(root + "/services/" + name + ".yaml", "name: " + name + "\nunit: " + unit +
                     "\nsocket: unix:///run/" + name + "/socket\naudio: {role: " + role + "}\n");
    };
    return plugin("web-radio", "mpd", "Music", "id: 1\n") && plugin("jukebox", "mpd", "Music", "id: 2\n") &&
           plugin("talker", "speech", "Navigation", "id: 3\n") && plugin("films", "page", "Music", "id: 4\n") && plugin("wrong", "mpd", "Navigation") &&
           service("mpd", "mpd.service", "Music") && service("speech", "speech.service", "Navigation") &&
           service("twin", "mpd.service", "Music") && service("odd", "odd.service", "Disco") &&
           // As audiod/README.md gives them.
           write(root + "/services/page.yaml", "name: page\nunit: ivx-system-ui.service\naudio: {role: Music}\n") &&
           write(root + "/services/nina.yaml", "name: nina\nunit: nina-car-core.service\naudio: {role: Assistant}\n") && plugin("mimic", "nina", "Assistant") &&
           // No view, and it may still make a sound; one without a system part has no business here.
           write(root + "/plugins/headless/plugin.yaml", "name: headless\ntargets: [ivx]\nneeds: [audio-focus/1]\n"
                 "system: {services: [{name: speech, provided_by: image, audio: {role: Navigation}}]}\n") &&
           write(root + "/plugins/silent/plugin.yaml", "name: silent\ntargets: [ivx]\n") &&
           // A part with several roles, its streams told apart by media.role (a projected phone), and the node that asks for it.
           write(root + "/services/projection.yaml", "name: projection\nunit: projection.service\nsocket: unix:///run/projection/socket\n"
                 "audio: {roles: [Music, Call]}\n") &&
           write(root + "/plugins/projector/plugin.yaml", "name: projector\ntargets: [ivx]\nid: 5\nneeds: [audio-focus/1]\n"
                 "system: {services: [{name: projection, provided_by: image, audio: {roles: [Call, Music]}}]}\n") &&
           // A phone's part: its plugin is a node and asks by the node port, so the part has no socket.
           write(root + "/services/phone.yaml", "name: phone\nunit: wireplumber@bluetooth.service\naudio: {role: Call}\n") &&
           write(root + "/plugins/dialer/plugin.yaml", "name: dialer\ntargets: [ivx]\nid: 6\nneeds: [audio-focus/1]\n"
                 "system: {services: [{name: phone, provided_by: image, audio: {role: Call}}]}\n");
}

struct Service {
    const QString program, root, socket;
    const QStringList more;
    QByteArray seen, errors;
    std::unique_ptr<QProcess> process;  // after what it writes to: it may still do so as it ends

    Service(const QString& program, const QString& root, const QStringList& more = {})
        : program(program), root(root), socket(root + "/audio.sock"), more(more) {}
    void launch() {
        process = std::make_unique<QProcess>();
        seen.clear();
        errors.clear();
        QObject::connect(process.get(), &QProcess::readyReadStandardOutput, process.get(),
                         [this] { seen += process->readAllStandardOutput(); });
        QObject::connect(process.get(), &QProcess::readyReadStandardError, process.get(),
                         [this] { errors += process->readAllStandardError(); });
        process->start(program, QStringList{"--socket", socket, "--plugins", root + "/plugins", "--services", root + "/services"} + more);
    }
    bool comes(auto there) { return comesUp(*process, "audio service", there, [this] { return errors + seen; }); }
    bool start() {
        launch();
        return comes([this] { return seen.contains("listening"); });
    }
    QByteArray tell(const QByteArray& command) {  // what it printed, once carried out
        const auto from = seen.size();
        process->write(command + "\n");
        if (!QTest::qWaitFor([&] { return seen.indexOf("done\n", from) >= 0; }, 20000)) qFatal("fixture: %s", command.constData());
        return seen.mid(from);
    }
    // The sound of a unit as it is heard: the gain, 0 while muted.
    bool heard(const QByteArray& unit, double gain) {
        const auto line = "volume " + unit + " " + QByteArray::number(gain, 'f', 4) + "\n";
        return QTest::qWaitFor([&] { return tell("volume").contains(line); }, 3000);
    }
    void kill() {
        process->kill();
        process->waitForFinished();
    }
};

struct Client {
    int fd = -1, last = 0;
    std::vector<QJsonObject> events;  // not yet asked for, in order

    explicit Client(const QString& socket, const QString& name = {}) {
        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        const auto path = socket.toUtf8();
        std::memcpy(address.sun_path, path.constData(), size_t(path.size()));
        fd = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
        // The file is there from the service's bind on, a moment before it listens.
        if (!QTest::qWaitFor([&] { return ::connect(fd, reinterpret_cast<const sockaddr*>(&address), sizeof address) == 0; }, 3000))
            qFatal("no port");
        if (!name.isEmpty()) raw(QJsonDocument(QJsonObject{{"op", "Hello"}, {"client", name}}).toJson());
    }
    ~Client() { close(); }
    void close() {
        if (fd >= 0) ::close(std::exchange(fd, -1));
    }
    void raw(const QByteArray& packet) { (void)::send(fd, packet.constData(), size_t(packet.size()), MSG_NOSIGNAL); }
    // The next packet; none after `ms`, {"closed": true} at the end.
    QJsonObject next(int ms = 3000) {
        pollfd ready{fd, POLLIN, 0};
        if (::poll(&ready, 1, ms) != 1) return {};
        QByteArray buffer(65536, 0);
        const auto size = ::recv(fd, buffer.data(), size_t(buffer.size()), 0);
        if (size <= 0) return {{"closed", true}};
        return QJsonDocument::fromJson(buffer.left(size)).object();
    }
    QJsonObject ask(QJsonObject request) {
        request["id"] = ++last;
        raw(QJsonDocument(request).toJson());
        for (;;) {
            const auto packet = next();
            if (packet.isEmpty() || packet.contains("closed")) return packet;
            if (packet["id"].toInt() == last) return packet;
            events.push_back(packet);
        }
    }
    QString reason(const QJsonObject& request) { return ask(request)["reason"].toString(); }
    // The next focus event is this one: state, notice, reason.
    bool told(const QString& state, const QString& notice, const QString& reason, bool resume = false) {
        const auto e = events.empty() ? next() : events.front();
        if (!events.empty()) events.erase(events.begin());
        if (e["event"] == "FocusStateChanged" && e["state"] == state && e["notice"] == notice &&
            e["reason"] == reason && e["resume"].toBool() == resume) return true;
        qCritical() << "expected" << state << notice << reason << resume << "got" << e;
        return false;
    }
    bool quiet(int ms = 200) { return events.empty() && next(ms).isEmpty(); }
};
