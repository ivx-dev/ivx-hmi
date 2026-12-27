#pragma once

#include "AudioService.h"
#include "CaptureService.h"
#include "Plugin.h"
#include <QJsonObject>
#include <QSet>
#include <QSocketNotifier>
#include <map>
#include <memory>
#include <optional>
#include <vector>

namespace ivx::audio {

// Who is at the other end: an installed plugin's host, or the System UI, which
// alone has the master control and sees the whole state.
struct Caller {
    QString name;
    bool control = false;
    bool operator==(const Caller& o) const { return name == o.name && control == o.control; }
};

// The caller of a systemd unit, or of a user under Theia's supervisor ("user:NAME", audio/Unit.h), or none. `plugins`: the installed ones.
std::optional<Caller> callerOf(const QString& unit, const QSet<QString>& plugins);

// What the installed plugins and the platform's table say about sound: the
// services of Config, and the plugins that may ask. `problems`: what was not used.
struct Installed {
    Config config;
    QSet<QString> plugins;
    std::map<uint32_t, QString> ids;  // those of them that are nodes, by their id
    QStringList problems;
};
Installed readInstalled(const QStringList& pluginRoots, const QString& servicesDir);

// The name in Config of `role` of the system part `part`: the part itself when that is its only role, NAME/Role when it
// has several. A role the part does not have gives a name Config does not know.
QString partOf(const Config& config, const QString& part, const QString& role);

// ivx-audiod's port (README.md): a SOCK_SEQPACKET socket, one JSON object per
// packet. The connection is the client's identity; when it closes, its leases end.
class Port : public QObject {
public:
    // Says who a new connection is; none refuses it.
    using Identify = std::function<std::optional<Caller>(int fd)>;

    // capture: who may hear the microphone; none, and its operations are not known here.
    Port(AudioService& service, Identify identify, CaptureService* capture = nullptr, QObject* parent = nullptr);
    ~Port() override;
    bool listen(const QString& path, QString* error);

private:
    struct Connection {
        int fd = -1;
        uint64_t id = 0;  // the client's id towards the policy; never reused
        Caller caller;
        std::unique_ptr<QSocketNotifier> readable;
        std::map<QString, Registered> streams;   // by service name
        std::map<LeaseId, std::string> leases;   // lease -> token, the most recent ones
        std::vector<QJsonObject> held;           // events caused by the request being answered
    };

    void accept();
    void read(uint64_t id);
    QJsonObject answer(Connection& c, const QJsonObject& request);
    QJsonObject control(const QJsonObject& request);
    QJsonObject hearing(Connection& c, const QJsonObject& request);
    void heard(const CaptureEvent& event);
    QJsonObject own(const Connection& c) const;
    void focus(const FocusEvent& event);
    void state(const Snapshot& snapshot);
    QJsonObject whole(const Snapshot& snapshot) const;
    void event(Connection& c, const QJsonObject& packet);
    void send(Connection& c, const QJsonObject& packet);
    void drop(uint64_t id, const QString& why);

    AudioService& service_;
    Identify identify_;
    CaptureService* capture_;
    uint64_t heardRevision_ = 0;
    QString path_;
    int listener_ = -1;
    std::unique_ptr<QSocketNotifier> incoming_;
    std::map<uint64_t, Connection> connections_;
    uint64_t next_ = 0;
    uint64_t answering_ = 0;  // the connection whose request is being answered
};

}  // namespace ivx::audio
