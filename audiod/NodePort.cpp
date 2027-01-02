#include "NodePort.h"
#include "Port.h"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
#include <chrono>
#include <ctime>
#include <fstream>
#include <future>
#include <utility>

namespace ivx::audio {

namespace {

constexpr uint64_t Ids = 1ull << 32;  // the socket's connections count from 1
constexpr size_t LeasesKept = 32;     // more than a client can have live
constexpr size_t StandInReadings = 32;   // the stand-in's directions: as many, and as often, as the array's (Respeaker.h)
constexpr uint64_t StandInEvery = 250;
constexpr Millis LongestTransient = 15000;
constexpr auto Patience = std::chrono::milliseconds(400);  // less than a plugin's own
constexpr auto KeptWait = std::chrono::seconds(10);        // a mute kept over a restart, without a Call turn
constexpr int KeptLook = 250;                               // ms: how often such a mute looks at the graph
constexpr const char* Marker = "/call-muted";

PluginAnswer refused(Reason reason) { return {reason}; }

}  // namespace

NodePort::NodePort(AudioService& service, std::map<uint32_t, QString> plugins, std::string seatFile, QObject* parent)
    : QObject(parent), service_(service), plugins_(std::move(plugins)), seatFile_(std::move(seatFile)) {
    connect(&service_, &AudioService::delivered, this, [this](const FocusEvent& e) { focus(e); });
    connect(&keeping_, &QTimer::timeout, this, [this] { look(); });
}

NodePort::~NodePort() {
    closing_ = true;  // who asks from here on is told that nothing was done
    service_.disconnect(this);
    clients_.clear();
    leaving_.clear();
    node_.reset();
}

bool NodePort::listen(QString* error) {
    std::string why;
    node_ = AudioNode::start(*this, &why);
    if (!node_) *error = QString::fromStdString(why);
    return bool(node_);
}

// The policy lives on this object's thread. A question it did not get to in time is
// withdrawn: the plugin is told so, and a grant it knows nothing of cannot happen.
std::optional<PluginAnswer> NodePort::asked(const PluginAsk& ask) {
    if (closing_) return std::nullopt;
    struct Question {
        std::atomic<bool> taken = false;
        std::promise<PluginAnswer> answer;
    };
    const auto q = std::make_shared<Question>();
    auto answered = q->answer.get_future();
    QMetaObject::invokeMethod(this, [this, q, ask] {
        if (!q->taken.exchange(true)) q->answer.set_value(answer(ask));
    }, Qt::QueuedConnection);
    if (answered.wait_for(Patience) != std::future_status::ready && !q->taken.exchange(true)) return std::nullopt;
    return answered.get();
}

// Nothing here touches the policy, waits, or goes to the log.
Heard NodePort::heard(uint64_t begins, uint64_t ends) {
    const bool standIn = !seatFile_.empty();
    if (!standIn && !directions_) return {};
    timespec t{};
    ::clock_gettime(CLOCK_MONOTONIC, &t);
    const auto now = uint64_t(t.tv_sec) * 1000 + uint64_t(t.tv_nsec) / 1000000;
    if (!begins || begins > ends || ends > now) return {Heard::NotDetermined, standIn, {}};
    if (!standIn) return {Heard::NotDetermined, false, directions_(begins, ends)};
    errno = 0;
    std::ifstream file(seatFile_);
    if (!file) return {errno == ENOENT ? Heard::Driver : Heard::NotDetermined, true, {}};
    std::string word;
    file >> word;
    // and directions, if it has any: as an array would hear a voice from there all the while, one after the other, and again
    std::vector<uint32_t> angles;
    for (uint32_t degrees; angles.size() < StandInReadings && file >> degrees && degrees < 360;) angles.push_back(degrees);
    std::vector<Heard::Reading> readings;
    for (uint64_t at = begins; !angles.empty() && at <= ends && readings.size() < StandInReadings; at += StandInEvery)
        readings.push_back({uint32_t(ends - at), angles[readings.size() % angles.size()]});
    return {word == "driver" ? Heard::Driver : word == "passenger" ? Heard::FrontPassenger : word == "rear" ? Heard::Rear
                                                                                             : Heard::NotDetermined, true, readings};
}

void NodePort::gone(uint32_t plugin) {
    QMetaObject::invokeMethod(this, [this, plugin] {
        const auto it = clients_.find(plugin);
        if (!before_.erase(plugin)) {
            if (it != clients_.end()) drop(plugin, "its address has gone");
            return;
        }
        // The process before this one. While both had the address, what is told may
        // have gone to that one: a new connection, and the last word once more.
        if (it == clients_.end()) return;
        auto& c = it->second;
        leave(std::exchange(c.teller, teller(c)));
        if (c.last) c.teller->tell(*c.last);
    }, Qt::QueuedConnection);
}

void NodePort::callMute(CallMute* mute, std::string folder) {
    mute_ = mute;
    muting_.reset();
    kept_.reset();
    folder_ = std::move(folder);
    marker_ = folder_.empty() ? std::string() : folder_ + Marker;
    // A marker of the service before: a call was muted when it ended. Any marker, an empty or a broken one too, and one
    // that cannot be looked at: muted.
    errno = 0;
    if (!marker_.empty() && (::access(marker_.c_str(), F_OK) == 0 || errno != ENOENT)) {
        kept_ = Kept{std::nullopt, std::chrono::steady_clock::now() + KeptWait};
        service_.note("node.mute kept: the service before this one ended during a muted call");
        keeping_.start(KeptLook);
    }
    applied_.reset();
    apply();  // at once: no Call turn yet, so muted, as the call's microphone was born
}

// A Call part's turn is granted (to whichever plugin).
bool NodePort::callGranted() const {
    for (const auto& [plugin, c] : clients_)
        for (const auto& [name, s] : c.streams)
            if (s.role == "call" && service_.policy().granted(s.stream)) return true;
    return false;
}

// Muted while no Call turn is granted, while its holder says so, and while a mute is kept over a restart; else heard.
CallMute::Outcome NodePort::apply() {
    if (!mute_) return CallMute::Outcome::Failed;
    const bool on = !callGranted() || muting_ || kept_;
    if (applied_ == on) return CallMute::Outcome::Done;
    const auto outcome = mute_->mute(on);
    if (outcome == CallMute::Outcome::Done) applied_ = on;
    return outcome;
}

// Every answer says whether this plugin's call is muted. A turn that ended on the way was told already (focus()).
PluginAnswer NodePort::answer(const PluginAsk& ask) {
    auto a = reply(ask);
    a.muted = (muting_ && muting_->plugin == ask.plugin) || (kept_ && kept_->holder && kept_->holder->plugin == ask.plugin);
    return a;
}

PluginAnswer NodePort::reply(const PluginAsk& ask) {
    if (!plugins_.count(ask.plugin))
        return ask.what == PluginAsk::Phase ? refusedPhase(ask.plugin, Reason::UnknownApp) : refused(Reason::UnknownApp);
    if (ask.start.empty()) return refused(Reason::InvalidValue);
    auto it = clients_.find(ask.plugin);
    if (it != clients_.end() && it->second.start != ask.start) {
        drop(ask.plugin, "replaced");
        it = clients_.end();
        before_.insert(ask.plugin);
    }
    if (ask.what == PluginAsk::Request) {
        if (!ask.mode || ask.duration > LongestTransient) return refused(Reason::InvalidValue);
        return request(client(ask), ask);
    }
    if (ask.what == PluginAsk::Phase) return phase(ask);
    if (it == clients_.end())
        return refused(ask.what == PluginAsk::Report || ask.what == PluginAsk::Route || ask.what == PluginAsk::Mute ? Reason::UnknownStream : Reason::UnknownLease);
    auto& c = it->second;
    auto& policy = service_.policy();
    const ClientId client{c.id, plugins_.at(c.plugin).toStdString()};
    if (ask.what == PluginAsk::Report) {
        const auto stream = c.streams.find(part(ask));
        if (stream == c.streams.end()) return refused(Reason::UnknownStream);
        return refused(ask.intent ? policy.reportIntent(client, stream->second.stream, *ask.intent) : Reason::InvalidValue);
    }
    if (ask.what == PluginAsk::Route) return route(c, ask);
    if (ask.what == PluginAsk::Mute) return mute(c, ask);
    const auto lease = c.leases.find(ask.lease);
    if (lease == c.leases.end()) return refused(Reason::UnknownLease);
    return refused(ask.what == PluginAsk::Renew ? policy.renew(client, lease->first, lease->second, policy.epoch())
                                                : policy.release(client, lease->first, lease->second, policy.epoch()));
}

// The plugin's client: made at its first request or phase, so that its going is noticed.
NodePort::Client& NodePort::client(const PluginAsk& ask) {
    auto it = clients_.find(ask.plugin);
    if (it == clients_.end()) {
        Client c;
        c.id = Ids + ++next_;
        c.plugin = ask.plugin;
        c.start = ask.start;
        c.teller = teller(c);
        it = clients_.emplace(ask.plugin, std::move(c)).first;
        service_.note(QString("node.client %1 id=%2").arg(plugins_.at(ask.plugin)).arg(ask.plugin));
    }
    return it->second;
}

// Taken only from who speaks for a part of the Call role; a turn it need not have, as a ring has none.
PluginAnswer NodePort::phase(const PluginAsk& ask) {
    const auto& services = service_.policy().config().services;
    const auto its = services.find(part(ask));
    if (its == services.end() || its->second.role != "call" || !its->second.clients.count(plugins_.at(ask.plugin).toStdString()))
        return refusedPhase(ask.plugin, Reason::UnknownStream);
    if (!ask.phase || !ask.revision) return refused(Reason::InvalidValue);
    auto& c = client(ask);
    if (ask.revision <= c.revision) return refused(Reason::Superseded);  // a late one
    c.revision = ask.revision;
    c.phase = *ask.phase;
    c.link = ask.link;
    phases();
    return refused(Reason::None);
}

PluginAnswer NodePort::refusedPhase(uint32_t plugin, Reason why) {
    service_.note(QString("node.phase refused id=%1 (%2 refused so far)").arg(plugin).arg(++phasesRefused_));
    return refused(why);
}

void NodePort::phases(bool told) {
    CallPhase top = CallPhase::None;
    std::string id;
    for (const auto& [plugin, c] : clients_)
        if (c.phase > top) {
            top = c.phase;
            id = std::to_string(plugin) + ":" + std::to_string(c.link);
        }
    if (top == phase_ && id == call_) return;
    phase_ = top;
    call_ = id;
    service_.note(QString("node.phase %1 %2").arg(top == CallPhase::Active ? "active" : top == CallPhase::Ringing ? "ringing" : "none",
                                                  QString::fromStdString(id)));
    service_.callPhase(top);
    if (!capture_) return;
    capture_->capture().call(top, id, told);
    capture_->settle();
}

// Which of the part's roles: without one, the part's only role (an ask of before roles were named).
std::string NodePort::part(const PluginAsk& ask) const {
    if (ask.role.empty()) return ask.service;
    return partOf(service_.policy().config(), QString::fromStdString(ask.service), QString::fromStdString(ask.role)).toStdString();
}

// Where a call is heard: only a part of the Call role that this process asked for, while its turn is granted.
PluginAnswer NodePort::route(Client& c, const PluginAsk& ask) {
    if (!ask.car) return refused(Reason::InvalidValue);
    const auto stream = c.streams.find(part(ask));
    if (stream == c.streams.end() || stream->second.role != "call") return refused(Reason::UnknownStream);
    if (!service_.policy().granted(stream->second.stream)) return refused(Reason::Denied);
    if (!card_) return refused(Reason::NoDevice);
    switch (card_->route(*ask.car)) {
    case CallCard::Outcome::Done:
        service_.note(QString("node.route %1 %2").arg(plugins_.at(c.plugin), *ask.car ? "car" : "handset"));
        return refused(Reason::None);
    case CallCard::Outcome::NoCard: return refused(Reason::NoDevice);
    case CallCard::Outcome::Failed: break;
    }
    return refused(Reason::BackendFailed);
}

// A call's mute: only a part of the Call role that this process asked for, while its turn is granted. Asked again in the
// state it is in: done, the same.
PluginAnswer NodePort::mute(Client& c, const PluginAsk& ask) {
    const auto stream = c.streams.find(part(ask));
    if (stream == c.streams.end() || stream->second.role != "call") return refused(Reason::UnknownStream);
    if (!service_.policy().granted(stream->second.stream)) return refused(Reason::Denied);
    if (!mute_) return refused(Reason::BackendFailed);
    if (ask.on) mark(true);  // before any answer says muted
    const auto before = muting_;
    kept_.reset();  // a mute kept over a restart: the Call holder has said
    keeping_.stop();
    if (ask.on) muting_ = Muting{c.plugin, stream->second.stream};
    else muting_.reset();
    if (apply() != CallMute::Outcome::Done) {
        muting_ = before;
        if (!muting_) mark(false);
        return refused(Reason::BackendFailed);
    }
    if (!ask.on) mark(false);
    service_.note(QString("node.mute %1 %2").arg(plugins_.at(c.plugin), ask.on ? "on" : "off"));
    return refused(Reason::None);
}

// The holder's mute lasts while its Call part's turn stands (granted, or suspended for a while). After every change of the
// turns the state is applied: muted while no Call turn is granted.
void NodePort::settle() {
    auto& policy = service_.policy();
    if (kept_ && kept_->holder && !policy.held(kept_->holder->stream)) unkeep("the Call part's turn is over");
    if (kept_ && !kept_->holder)  // the Call holder takes its turn again: the mute is kept until it says
        for (const auto& [plugin, c] : clients_)
            for (const auto& [name, s] : c.streams)
                if (!kept_->holder && s.role == "call" && policy.granted(s.stream)) {
                    kept_->holder = Muting{plugin, s.stream};
                    service_.note(QString("node.mute kept for %1 until it says").arg(plugins_.at(plugin)));
                }
    std::optional<uint32_t> over;  // the plugin whose mute ended with its turn
    if (muting_ && !policy.held(muting_->stream)) {
        over = muting_->plugin;
        muting_.reset();
    }
    apply();  // a Call turn granted, or none left
    if (!over) return;
    mark(false);
    service_.note(QString("node.mute %1 off: its turn is over").arg(plugins_.count(*over) ? plugins_.at(*over) : QString::number(*over)));
}

// A mute kept over a restart ends without a Call turn in its first 10 s, or when no call's microphone is left.
void NodePort::look() {
    if (!kept_) return keeping_.stop();
    if (!kept_->holder && std::chrono::steady_clock::now() >= kept_->until) return unkeep("no Call turn within 10 s of the start");
    if (mute_ && mute_->present() == CallMute::Presence::None) unkeep("no call's microphone is left");
}

void NodePort::unkeep(const QString& why) {
    kept_.reset();
    keeping_.stop();
    apply();  // heard if a Call turn is granted; else muted still, as born
    mark(false);
    service_.note("node.mute kept no more: " + why);
}

// The marker is written, and on the disk, before an answer says muted; it goes after the call is heard again.
void NodePort::mark(bool on) {
    if (marker_.empty()) return;
    if (!on) {
        if (::unlink(marker_.c_str()) != 0 && errno != ENOENT)
            service_.note(QString("node.mute: the marker stays (%1): a restart keeps the call muted a while").arg(std::strerror(errno)));
        return;
    }
    const int fd = ::open(marker_.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    bool kept = fd >= 0 && ::write(fd, "muted\n", 6) == 6 && ::fsync(fd) == 0;
    const int why = errno;
    if (fd >= 0) ::close(fd);
    if (const int dir = ::open(folder_.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC); dir >= 0) {
        kept = ::fsync(dir) == 0 && kept;
        ::close(dir);
    }
    if (!kept) service_.note(QString("node.mute: no marker (%1): a restart would unmute").arg(std::strerror(why)));
}

PluginAnswer NodePort::request(Client& c, const PluginAsk& ask) {
    auto& policy = service_.policy();
    const ClientId client{c.id, plugins_.at(c.plugin).toStdString()};
    const auto name = part(ask);
    auto stream = c.streams.find(name);
    if (stream == c.streams.end()) {
        const auto r = policy.registerService(client, name);
        if (r.reason != Reason::None) return refused(r.reason);
        stream = c.streams.emplace(name, r).first;
    }
    const auto r = policy.request(client, stream->second.stream, stream->second.token, policy.epoch(), *ask.mode, ask.duration);
    if (r.lease) {
        c.leases[r.lease] = r.token;
        if (c.leases.size() > LeasesKept) c.leases.erase(c.leases.begin());
    }
    return {r.reason, r.lease, r.state};
}

std::unique_ptr<Teller> NodePort::teller(Client& c) {
    const auto serial = c.telling = ++next_;
    return node_->teller(c.plugin, [this, plugin = c.plugin, serial] {
        QMetaObject::invokeMethod(this, [this, plugin, serial] {
            const auto lost = clients_.find(plugin);
            if (lost != clients_.end() && lost->second.telling == serial) drop(plugin, "cannot be told");
        }, Qt::QueuedConnection);
    });
}

void NodePort::leave(std::unique_ptr<Teller> teller) {
    teller->close();
    leaving_.erase(std::remove_if(leaving_.begin(), leaving_.end(), [](const auto& t) { return t->closed(); }), leaving_.end());
    leaving_.push_back(std::move(teller));
}

void NodePort::drop(uint32_t plugin, const QString& why) {
    auto left = clients_.extract(plugin);
    auto& c = left.mapped();
    service_.note(QString("node.gone %1 id=%2 %3").arg(plugins_.at(plugin)).arg(plugin).arg(why));
    leave(std::move(c.teller));
    service_.policy().clientGone(c.id);  // its turns end, and focus() then ends a mute of theirs
    phases(false);                       // what it told of a ring or a call ends with it, but nobody has said that the call is over
}

void NodePort::focus(const FocusEvent& e) {
    for (auto& [plugin, c] : clients_)
        if (c.id == e.pid) {
            c.last = e;
            c.teller->tell(e);
        }
    settle();
}

}  // namespace ivx::audio
