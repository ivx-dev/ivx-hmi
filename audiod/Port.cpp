#include "Port.h"
#include "Wire.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <cerrno>
#include <cstring>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace ivx::audio {

namespace {

constexpr size_t LeasesKept = 32;  // more than a client can have live

// The roles as plugins and the platform's table write them, and the policy's own names.
constexpr std::pair<const char*, const char*> Roles[] = {
    {"Music", "media"}, {"Navigation", "navigation"}, {"Assistant", "nina_tts"}, {"Call", "call"}, {"System", "system"}};
constexpr auto Nina = "Nina";            // no plugin's name: those have no capitals

std::string policyRole(const QString& role) {
    for (const auto& [theirs, ours] : Roles)
        if (role == QLatin1String(theirs)) return ours;
    return {};
}

QString publicRole(const std::string& role) {
    for (const auto& [theirs, ours] : Roles)
        if (role == ours) return theirs;
    return QString::fromStdString(role);
}

QJsonObject refused(Reason reason) { return {{"reason", wire::text(reason)}}; }

// The policy's name of a part's role: the part's own name when it has one role, NAME/Role of several.
std::string roleEntry(const QString& part, const QString& role) { return (part + "/" + role).toStdString(); }

// A whole number in [0, most], or none.
std::optional<uint64_t> number(const QJsonValue& v, double most) {
    const double d = v.toDouble(-1);
    if (!(d >= 0 && d <= most) || d != double(uint64_t(d))) return std::nullopt;
    return uint64_t(d);
}

}  // namespace

std::optional<Caller> callerOf(const QString& unit, const QSet<QString>& plugins) {
    if (unit == "ivx-system-ui.service") return Caller{"system-ui", true};
    if (unit == "nina-car-core.service" || unit == "user:nina") return Caller{Nina, false};  // a unit, or a child of Theia's supervisor
    static const QRegularExpression host("\\A(?:nina-plugin@(.+)\\.service|user:ivx-(.+))\\z");
    const auto found = host.match(unit);
    const auto name = found.captured(1) + found.captured(2);
    if (name.isEmpty() || !plugins.contains(name)) return std::nullopt;
    return Caller{name, false};
}

Installed readInstalled(const QStringList& pluginRoots, const QString& servicesDir) {
    Installed out;
    out.config = Config::reference();
    const auto platform = readPlatform(servicesDir, {"ivx-view/1", "ivx-view/2", "web-view/1", "audio-focus/1"});
    for (const auto& file : platform.refused) out.problems << "platform table: " + file;
    QSet<QString> units;
    for (const auto& [name, service] : platform.services) {
        if (service.roles.isEmpty()) continue;
        // One bad entry must not take the car's sound away: it is left out, and said.
        QString unknown;
        for (const auto& role : service.roles)
            if (policyRole(role).empty()) unknown = role;
        if (!unknown.isEmpty())
            out.problems << QString("platform table: %1: no such audio role: %2").arg(name, unknown);
        else if (units.contains(service.unit))
            out.problems << QString("platform table: %1: %2 is already another service's").arg(name, service.unit);
        else if (service.roles.size() == 1) {
            units.insert(service.unit);
            auto& e = out.config.services[name.toStdString()] = {service.unit.toStdString(), policyRole(service.roles[0]), {}, {}};
            if (service.roles[0] == Assistant) e.clients.insert(Nina);
        } else {  // several: one part per role, its streams told apart by media.role (never Assistant: readPlatform refuses it)
            units.insert(service.unit);
            for (const auto& role : service.roles)
                out.config.services[roleEntry(name, role)] = {service.unit.toStdString(), policyRole(role), {}, role.toStdString()};
        }
    }
    for (const auto& entry : pluginDirs(pluginRoots)) {
        if (entry.shadowed) {
            out.problems << "plugin " + entry.name + ": " + Shadowed;
            continue;
        }
        const auto plugin = readPlugin(entry.path);
        // Skipped is for having no view, and that is no reason here.
        const auto why = plugin.outcome == PluginRead::Refused ? plugin.reason : unmet(plugin.manifest, platform);
        if (!why.isEmpty()) {
            out.problems << "plugin " + entry.name + ": " + why;
            continue;
        }
        if (plugin.manifest.services.empty()) continue;  // it has nothing to ask for
        out.plugins.insert(plugin.manifest.name);
        if (const auto id = plugin.manifest.id; id && !out.ids.emplace(id, plugin.manifest.name).second)
            out.problems << QString("plugin %1: id %2 is already %3's").arg(plugin.manifest.name).arg(id).arg(out.ids.at(id));
        for (const auto& [name, roles] : plugin.manifest.services) {
            if (auto s = out.config.services.find(name.toStdString()); s != out.config.services.end())
                s->second.clients.insert(plugin.manifest.name.toStdString());
            for (const auto& role : roles)
                if (auto s = out.config.services.find(roleEntry(name, role)); s != out.config.services.end())
                    s->second.clients.insert(plugin.manifest.name.toStdString());
        }
    }
    return out;
}

QString partOf(const Config& config, const QString& part, const QString& role) {
    const auto only = config.services.find(part.toStdString());
    if (only != config.services.end() && publicRole(only->second.role) == role) return part;
    return QString::fromStdString(roleEntry(part, role));
}

Port::Port(AudioService& service, Identify identify, CaptureService* capture, QObject* parent)
    : QObject(parent), service_(service), identify_(std::move(identify)), capture_(capture) {
    if (capture_) {
        connect(capture_, &CaptureService::delivered, this, [this](const CaptureEvent& e) { heard(e); });
        connect(capture_, &CaptureService::changed, this, [this] { state(service_.policy().snapshot()); });
    }
    connect(&service_, &AudioService::delivered, this, [this](const FocusEvent& e) { focus(e); });
    connect(&service_, &AudioService::published, this, [this](const Snapshot& s) { state(s); });
}

Port::~Port() {
    service_.disconnect(this);
    if (capture_) capture_->disconnect(this);
    for (const auto& [id, c] : connections_) ::close(c.fd);
    if (listener_ < 0) return;
    ::close(listener_);
    ::unlink(QFile::encodeName(path_).constData());
}

bool Port::listen(const QString& path, QString* error) {
    const auto failed = [&](const char* what) {
        *error = QString("%1: %2: %3").arg(path, what, std::strerror(errno));
        return false;
    };
    const QByteArray file = QFile::encodeName(path);
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    if (file.size() >= qsizetype(sizeof address.sun_path)) {
        errno = ENAMETOOLONG;
        return failed("path");
    }
    std::memcpy(address.sun_path, file.constData(), size_t(file.size()));
    struct stat found{};
    if (::lstat(file.constData(), &found) == 0 && S_ISSOCK(found.st_mode)) ::unlink(file.constData());
    listener_ = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (listener_ < 0) return failed("socket");
    if (::bind(listener_, reinterpret_cast<const sockaddr*>(&address), sizeof address) != 0) {
        ::close(listener_);
        listener_ = -1;
        return failed("bind");
    }
    path_ = path;
    // Anyone may knock: who may speak is decided by who they are, not by the file (README).
    if (::chmod(file.constData(), 0666) != 0) return failed("chmod");
    if (::listen(listener_, 16) != 0) return failed("listen");
    incoming_ = std::make_unique<QSocketNotifier>(listener_, QSocketNotifier::Read);
    connect(incoming_.get(), &QSocketNotifier::activated, this, [this] { accept(); });
    return true;
}

void Port::accept() {
    const int fd = ::accept4(listener_, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
    if (fd < 0) return;
    Connection c;
    c.fd = fd;
    const auto caller = identify_(fd);
    if (!caller) {
        service_.note("port.refused");
        // Closed with a packet unread, the caller would get a reset and not the reason.
        ::shutdown(fd, SHUT_RD);
        for (char unread[256]; ::recv(fd, unread, sizeof unread, 0) > 0;) {}
        send(c, {{"event", "Refused"}, {"reason", wire::text(Reason::UnknownApp)}});
        ::close(fd);
        return;
    }
    // One connection per client: a restarted one takes over from its predecessor.
    for (const auto& [id, other] : connections_)
        if (other.caller == *caller) {
            drop(id, "replaced");
            break;
        }
    c.id = ++next_;
    c.caller = *caller;
    const auto id = c.id;
    c.readable = std::make_unique<QSocketNotifier>(fd, QSocketNotifier::Read);
    connect(c.readable.get(), &QSocketNotifier::activated, this, [this, id] { read(id); });
    auto& kept = connections_[id] = std::move(c);
    service_.note(QString("port.client %1 connection=%2").arg(caller->name).arg(id));
    send(kept, {{"event", "Hello"}, {"version", wire::Version},
                {"epoch", QString::number(service_.policy().epoch())}, {"client", caller->name}});
}

void Port::read(uint64_t id) {
    const auto it = connections_.find(id);
    if (it == connections_.end()) return;
    Connection& c = it->second;
    char buffer[wire::MaxRequest];
    const auto size = ::recv(c.fd, buffer, sizeof buffer, MSG_TRUNC);
    if (size < 0 && (errno == EAGAIN || errno == EINTR)) return;
    if (size <= 0) return drop(id, "closed");
    if (size > qsizetype(sizeof buffer)) return drop(id, "a packet too large");
    const auto document = QJsonDocument::fromJson(QByteArray(buffer, size));
    if (!document.isObject()) return drop(id, "not a JSON object");
    const auto request = document.object();
    answering_ = id;  // what the request causes for this client follows its answer
    auto reply = answer(c, request);
    answering_ = 0;
    reply["id"] = request["id"];
    send(c, reply);
    for (const auto& packet : std::exchange(c.held, {})) send(c, packet);
}

QJsonObject Port::answer(Connection& c, const QJsonObject& request) {
    auto& policy = service_.policy();
    const ClientId client{c.id, c.caller.name.toStdString()};
    const auto op = request["op"].toString();
    if (op == "GetSnapshot") return c.caller.control ? whole(policy.snapshot()) : own(c);
    if (op == "AudioControlIntent" || op == "ActivityContextChanged")
        return c.caller.control ? control(request) : refused(Reason::Denied);

    if (capture_ && (op == "RequestCapture" || op == "ReleaseCapture" || op == "MicrophoneMute" || op == "AssistantActivated")) {
        const auto reply = hearing(c, request);
        capture_->settle();
        return reply;
    }

    // Nina's sound_stop (Policy::endMedia): what the media role plays ends for good. Only she may ask it; how many ended.
    if (op == "EndMedia") {
        if (c.caller.name != Nina) return refused(Reason::Denied);
        return {{"reason", "None"}, {"ended", policy.endMedia()}};
    }

    if (op == "RenewFocus" || op == "ReleaseFocus") {
        const auto lease = c.leases.find(number(request["lease"], 1e15).value_or(0));
        if (lease == c.leases.end()) return refused(Reason::UnknownLease);
        return refused(op == "RenewFocus" ? policy.renew(client, lease->first, lease->second, policy.epoch())
                                          : policy.release(client, lease->first, lease->second, policy.epoch()));
    }

    // `role`: which of a part's several roles; without it, the part's only one.
    const auto name = request["role"].isUndefined() ? request["stream"].toString()
                                                     : partOf(policy.config(), request["stream"].toString(), request["role"].toString());
    auto stream = c.streams.find(name);
    if (op == "RegisterStream") {
        if (stream == c.streams.end()) {
            const auto r = policy.registerService(client, name.toStdString());
            if (r.reason != Reason::None) return refused(r.reason);
            stream = c.streams.emplace(name, r).first;
        }
        return {{"reason", "None"}, {"role", publicRole(stream->second.role)}};
    }
    if (op != "RequestFocus" && op != "ReportPlaybackIntent") return refused(Reason::InvalidValue);
    if (stream == c.streams.end()) return refused(Reason::UnknownStream);
    if (op == "ReportPlaybackIntent") {
        const auto intent = wire::intent(request["intent"].toString());
        return refused(intent ? policy.reportIntent(client, stream->second.stream, *intent) : Reason::InvalidValue);
    }
    const auto mode = wire::mode(request["mode"].toString());
    const auto duration = number(request["durationMs"].isUndefined() ? QJsonValue(0) : request["durationMs"], 15000);
    if (!mode || !duration) return refused(Reason::InvalidValue);
    const auto r = policy.request(client, stream->second.stream, stream->second.token, policy.epoch(), *mode, *duration);
    if (r.lease) {
        c.leases[r.lease] = r.token;
        if (c.leases.size() > LeasesKept) c.leases.erase(c.leases.begin());
    }
    return {{"reason", wire::text(r.reason)}, {"lease", qint64(r.lease)}, {"state", wire::text(r.state)}};
}

// The microphone (audio/Capture.h). Who asks to hear has registered its voice here, and is known by that name.
QJsonObject Port::hearing(Connection& c, const QJsonObject& request) {
    auto& capture = capture_->capture();
    const auto op = request["op"].toString();
    const auto name = request["stream"].toString();
    if (op == "MicrophoneMute" || op == "AssistantActivated") {
        if (!c.caller.control) return refused(Reason::Denied);
        if (op == "AssistantActivated") {
            const auto why = capture.activated(name.toStdString());
            if (why == Refusal::None)  // it asks again itself
                for (auto& [id, other] : connections_)
                    if (other.streams.count(name)) event(other, {{"event", "AssistantActivated"}, {"stream", name}});
            return {{"reason", wire::text(why)}};
        }
        if (!request["mute"].isBool()) return refused(Reason::InvalidValue);
        capture.mute(request["mute"].toBool());
        return refused(Reason::None);
    }
    if (!c.streams.count(name) && op == "RequestCapture") return refused(Reason::UnknownStream);
    if (op == "ReleaseCapture") {
        for (const auto& [stream, r] : c.streams) capture.release(stream.toStdString(), number(request["route"], 1e15).value_or(0));
        return refused(Reason::None);
    }
    const auto purpose = wire::purpose(request["purpose"].toString());
    if (!purpose) return refused(Reason::InvalidValue);
    const auto a = capture.request(name.toStdString(), *purpose);
    if (!a.route) return {{"reason", wire::text(a.why)}};
    return {{"reason", "None"}, {"route", qint64(a.route)}, {"state", "Opening"}};
}

void Port::heard(const CaptureEvent& e) {
    const auto stream = QString::fromStdString(e.app);
    if (e.what == CaptureEvent::CallOver) {  // she asks for `Wake` again; no route yet, so no revision
        for (auto& [id, c] : connections_)
            if (c.streams.count(stream)) event(c, {{"event", "CallOver"}, {"stream", stream}});
        return;
    }
    ++heardRevision_;
    for (auto& [id, c] : connections_) {
        if (!c.streams.count(stream)) continue;
        QJsonObject packet{{"event", "CaptureStateChanged"}, {"revision", qint64(heardRevision_)}, {"stream", stream},
                           {"route", qint64(e.route)}, {"state", e.what == CaptureEvent::Granted ? "Granted" : "Ended"}};
        if (e.what == CaptureEvent::Ended) packet["reason"] = wire::text(e.why);
        event(c, packet);
    }
}

// The System UI's: the master volume and mute, and L8's activity.
QJsonObject Port::control(const QJsonObject& request) {
    auto& policy = service_.policy();
    if (request["op"].toString() == "ActivityContextChanged") {
        policy.observeActivity({request["activity"].toString().toStdString(), 0,
                                request["presentation"].toString().toStdString(),
                                number(request["revision"], 1e15).value_or(0)});
        return refused(Reason::None);
    }
    const Binding binding{request["binding"]["id"].toString().toStdString(),
                          number(request["binding"]["revision"], 1e15).value_or(0)};
    if (request["gain"].isDouble())
        return refused(policy.setUserVolume(binding, policy.epoch(), request["gain"].toDouble()));
    if (request["mute"].isBool()) return refused(policy.setUserMute(binding, policy.epoch(), request["mute"].toBool()));
    const double steps = request["steps"].toDouble(1000);
    if (std::abs(steps) > 100 || steps != int(steps)) return refused(Reason::InvalidValue);
    return refused(policy.stepUserVolume(binding, policy.epoch(), int(steps)));
}

// A plugin sees its own streams and leases, nobody else's.
QJsonObject Port::own(const Connection& c) const {
    const auto s = service_.policy().snapshot();
    QJsonArray streams, leases;
    for (const auto& [name, r] : c.streams) {
        for (const auto& v : s.streams)
            if (v.stream == r.stream) streams.append(QJsonObject{{"stream", name}, {"role", publicRole(v.role)}});
        for (const auto& l : s.leases)
            if (l.stream == r.stream)
                leases.append(QJsonObject{{"lease", qint64(l.lease)}, {"stream", name}, {"state", wire::text(l.state)}});
    }
    return {{"reason", "None"}, {"revision", qint64(s.revision)}, {"streams", streams}, {"leases", leases}};
}

void Port::focus(const FocusEvent& e) {
    const auto it = connections_.find(e.pid);
    if (it == connections_.end()) return;  // the service's own clients, or one that has gone
    for (const auto& [name, r] : it->second.streams)
        if (r.stream == e.stream)
            event(it->second, {{"event", "FocusStateChanged"}, {"revision", qint64(e.revision)},
                               {"lease", qint64(e.lease)}, {"stream", name}, {"state", wire::text(e.state)},
                               {"notice", wire::text(e.notice)}, {"reason", wire::text(e.reason)},
                               {"resume", e.resume}});
}

QJsonObject Port::whole(const Snapshot& s) const {
    QJsonObject all{{"reason", "None"}, {"backend", service_.backendName()}, {"error", service_.error()}, {"snapshot", wire::encode(s)}};
    const auto call = service_.callPhase();
    all["callPhase"] = call == CallPhase::Active ? "Active" : call == CallPhase::Ringing ? "Ringing" : "None";
    if (capture_) all["capture"] = wire::encode(capture_->state());
    return all;
}

void Port::state(const Snapshot& s) {
    for (auto& [id, c] : connections_) {
        if (!c.caller.control) continue;
        auto packet = whole(s);
        packet["event"] = "AudioStateChanged";
        event(c, packet);
    }
}

void Port::event(Connection& c, const QJsonObject& packet) {
    if (c.id == answering_) c.held.push_back(packet);
    else send(c, packet);
}

void Port::send(Connection& c, const QJsonObject& packet) {
    const auto text = QJsonDocument(packet).toJson(QJsonDocument::Compact);
    if (::send(c.fd, text.constData(), size_t(text.size()), MSG_NOSIGNAL | MSG_DONTWAIT) == text.size() || !c.id) return;
    // It does not read, or it has gone. Not from inside the policy's call.
    ::shutdown(c.fd, SHUT_RDWR);
    QMetaObject::invokeMethod(this, [this, id = c.id] { drop(id, "does not read"); }, Qt::QueuedConnection);
}

void Port::drop(uint64_t id, const QString& why) {
    const auto it = connections_.find(id);
    if (it == connections_.end()) return;
    service_.note(QString("port.gone %1 connection=%2 %3").arg(it->second.caller.name).arg(id).arg(why));
    it->second.readable->setEnabled(false);
    it->second.readable.release()->deleteLater();  // we may be in its signal
    ::close(it->second.fd);
    const auto streams = std::move(it->second.streams);
    connections_.erase(it);
    service_.policy().clientGone(id);
    if (!capture_) return;
    for (const auto& [name, r] : streams) capture_->capture().gone(name.toStdString());
    capture_->settle();
}

}  // namespace ivx::audio
