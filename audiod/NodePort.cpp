#include "NodePort.h"
#include "Port.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <ctime>
#include <fstream>
#include <future>
#include <utility>

namespace ivx::audio {

namespace {

constexpr uint64_t Ids = 1ull << 32;  // the socket's connections count from 1
constexpr size_t LeasesKept = 32;     // more than a client can have live
constexpr Millis LongestTransient = 15000;
constexpr auto Patience = std::chrono::milliseconds(400);  // less than a plugin's own

PluginAnswer refused(Reason reason) { return {reason}; }

}  // namespace

NodePort::NodePort(AudioService& service, std::map<uint32_t, QString> plugins, std::string seatFile, QObject* parent)
    : QObject(parent), service_(service), plugins_(std::move(plugins)), seatFile_(std::move(seatFile)) {
    connect(&service_, &AudioService::delivered, this, [this](const FocusEvent& e) { focus(e); });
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
    if (seatFile_.empty()) return {};
    timespec t{};
    ::clock_gettime(CLOCK_MONOTONIC, &t);
    const auto now = uint64_t(t.tv_sec) * 1000 + uint64_t(t.tv_nsec) / 1000000;
    if (!begins || begins > ends || ends > now) return {Heard::NotDetermined, true};
    errno = 0;
    std::ifstream file(seatFile_);
    if (!file) return {errno == ENOENT ? Heard::Driver : Heard::NotDetermined, true};
    std::string word;
    file >> word;
    return {word == "driver" ? Heard::Driver : word == "passenger" ? Heard::FrontPassenger : word == "rear" ? Heard::Rear
                                                                                             : Heard::NotDetermined, true};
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

void NodePort::callMute(CallMute* mute) {
    mute_ = mute;
    muting_.reset();
    if (mute_) mute_->mute(false);
}

// Every answer says whether this plugin's call is muted. A turn that ended on the way was told already (focus()).
PluginAnswer NodePort::answer(const PluginAsk& ask) {
    auto a = reply(ask);
    a.muted = muting_ && muting_->plugin == ask.plugin;
    return a;
}

PluginAnswer NodePort::reply(const PluginAsk& ask) {
    if (!plugins_.count(ask.plugin)) return refused(Reason::UnknownApp);
    if (ask.start.empty()) return refused(Reason::InvalidValue);
    auto it = clients_.find(ask.plugin);
    if (it != clients_.end() && it->second.start != ask.start) {
        drop(ask.plugin, "replaced");
        it = clients_.end();
        before_.insert(ask.plugin);
    }
    if (ask.what == PluginAsk::Request) {
        if (!ask.mode || ask.duration > LongestTransient) return refused(Reason::InvalidValue);
        if (it == clients_.end()) {
            Client c;
            c.id = Ids + ++next_;
            c.plugin = ask.plugin;
            c.start = ask.start;
            c.teller = teller(c);
            it = clients_.emplace(ask.plugin, std::move(c)).first;
            service_.note(QString("node.client %1 id=%2").arg(plugins_.at(ask.plugin)).arg(ask.plugin));
        }
        return request(it->second, ask);
    }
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
    if (!mute_ || mute_->mute(ask.on) != CallMute::Outcome::Done) return refused(Reason::BackendFailed);
    if (ask.on) muting_ = Muting{c.plugin, stream->second.stream};
    else muting_.reset();
    service_.note(QString("node.mute %1 %2").arg(plugins_.at(c.plugin), ask.on ? "on" : "off"));
    return refused(Reason::None);
}

// The mute lasts while the Call part's turn stands (granted, or suspended for a while); then the call is heard again.
void NodePort::settle() {
    if (!muting_ || service_.policy().held(muting_->stream)) return;
    const auto plugin = muting_->plugin;
    muting_.reset();
    if (mute_) mute_->mute(false);
    service_.note(QString("node.mute %1 off: its turn is over").arg(plugins_.count(plugin) ? plugins_.at(plugin) : QString::number(plugin)));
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
