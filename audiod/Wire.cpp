#include "Wire.h"
#include <QJsonArray>
#include <iterator>

namespace ivx::audio::wire {

namespace {

// In the order of the enumerations in Audio.h.
constexpr const char* States[] = {"Requested", "Delayed", "Pending", "Active", "Suspended", "Released", "Revoked", "Denied"};
constexpr const char* Notices[] = {"None", "Granted", "Restored", "Loss", "LossTransient", "LossTransientCanDuck"};
constexpr const char* Reasons[] = {
    "None", "UnknownApp", "UnknownStream", "UnknownLease", "NotOwner", "StaleEpoch", "StaleToken", "QueueFull",
    "Denied", "Expired", "OwnerGone", "BackendFailed", "BackendTimeout", "BackendRestarted", "BackendDegraded",
    "Preempted", "UserIntent", "Released", "Superseded", "StaleBinding", "InvalidValue", "InUse", "NoDevice"};
constexpr const char* Refusals[] = {
    "None", "UnknownApp", "NotAllowed", "Muted", "NoDevice", "InCall", "NoCall", "InUse", "NotActivated", "NotReady",
    "TakenByCall", "TakenByMute", "DeviceGone", "OwnerGone", "Released", "Failed"};
constexpr const char* Purposes[] = {"Wake", "Speech", "BargeIn", "Call", "Recording"};
constexpr const char* Modes[] = {"GAIN", "GAIN_TRANSIENT", "GAIN_TRANSIENT_MAY_DUCK"};
constexpr const char* Intents[] = {"Playing", "Paused", "Stopped", "SourceChanged"};
static_assert(std::size(States) == size_t(LeaseState::Denied) + 1);
static_assert(std::size(Notices) == size_t(Notice::LossTransientCanDuck) + 1);
static_assert(std::size(Reasons) == size_t(Reason::NoDevice) + 1);
static_assert(std::size(Refusals) == size_t(Refusal::Failed) + 1);
static_assert(std::size(Purposes) == size_t(Purpose::Recording) + 1);
static_assert(std::size(Modes) == size_t(FocusMode::GainTransientMayDuck) + 1);
static_assert(std::size(Intents) == size_t(Intent::SourceChanged) + 1);

template <typename E, size_t N>
std::optional<E> find(const char* const (&names)[N], const QString& text) {
    for (size_t i = 0; i < N; ++i)
        if (text == QLatin1String(names[i])) return E(i);
    return std::nullopt;
}

// 64-bit numbers that may not fit a JSON number go as text.
uint64_t big(const QJsonValue& v) { return v.toString().toULongLong(); }
uint64_t count(const QJsonValue& v) { return uint64_t(std::max<qint64>(0, v.toInteger())); }
QString str(const std::string& s) { return QString::fromStdString(s); }

}  // namespace

QString text(LeaseState s) { return States[size_t(s)]; }
QString text(Notice n) { return Notices[size_t(n)]; }
QString text(Reason r) { return Reasons[size_t(r)]; }
QString text(Refusal r) { return Refusals[size_t(r)]; }
QString text(Purpose p) { return Purposes[size_t(p)]; }
std::optional<Purpose> purpose(const QString& text) { return find<Purpose>(Purposes, text); }
Reason reason(const QString& text) { return find<Reason>(Reasons, text).value_or(Reason::InvalidValue); }
std::optional<FocusMode> mode(const QString& text) { return find<FocusMode>(Modes, text); }
std::optional<Intent> intent(const QString& text) { return find<Intent>(Intents, text); }

QJsonObject encode(const Snapshot& s) {
    QJsonArray leases, streams;
    for (const auto& l : s.leases)
        leases.append(QJsonObject{{"lease", qint64(l.lease)}, {"stream", qint64(l.stream)}, {"role", str(l.role)},
                                  {"mode", Modes[size_t(l.mode)]}, {"state", text(l.state)}});
    for (const auto& v : s.streams)
        streams.append(QJsonObject{{"stream", qint64(v.stream)}, {"app", str(v.app)}, {"role", str(v.role)},
                                   {"node", qint64(v.node)}, {"policyGain", v.policyGain},
                                   {"effectiveGain", v.effectiveGain}, {"muted", v.muted},
                                   {"confirmed", v.confirmed}, {"intent", Intents[size_t(v.intent)]}});
    return {{"epoch", QString::number(s.epoch)}, {"revision", qint64(s.revision)}, {"baseGain", s.baseGain},
            {"userMute", s.userMute}, {"degraded", s.degraded},
            {"binding", QJsonObject{{"id", str(s.binding.id)}, {"revision", qint64(s.binding.revision)}}},
            {"leases", leases}, {"streams", streams}};
}

QJsonObject encode(const CaptureState& s) {
    QJsonArray hearing, activated;
    for (const auto& app : s.hearing) hearing.append(str(app));
    for (const auto& app : s.activated) activated.append(str(app));
    return {{"device", s.device}, {"muted", s.muted}, {"hearing", hearing}, {"activated", activated}, {"stuck", s.stuck}};
}

Snapshot decode(const QJsonObject& o) {
    Snapshot s;
    s.epoch = big(o["epoch"]);
    s.revision = count(o["revision"]);
    s.baseGain = o["baseGain"].toDouble();
    s.userMute = o["userMute"].toBool();
    s.degraded = o["degraded"].toBool();
    s.binding = {o["binding"]["id"].toString().toStdString(), count(o["binding"]["revision"])};
    for (const auto& value : o["leases"].toArray()) {
        const auto item = value.toObject();
        LeaseView l;
        l.lease = count(item["lease"]);
        l.stream = count(item["stream"]);
        l.role = item["role"].toString().toStdString();
        l.mode = mode(item["mode"].toString()).value_or(FocusMode::Gain);
        l.state = find<LeaseState>(States, item["state"].toString()).value_or(LeaseState::Requested);
        s.leases.push_back(l);
    }
    for (const auto& value : o["streams"].toArray()) {
        const auto item = value.toObject();
        StreamView v;
        v.stream = count(item["stream"]);
        v.app = item["app"].toString().toStdString();
        v.role = item["role"].toString().toStdString();
        v.node = count(item["node"]);
        v.policyGain = item["policyGain"].toDouble();
        v.effectiveGain = item["effectiveGain"].toDouble();
        v.muted = item["muted"].toBool(true);
        v.confirmed = item["confirmed"].toBool();
        v.intent = intent(item["intent"].toString()).value_or(Intent::Stopped);
        s.streams.push_back(v);
    }
    return s;
}

}  // namespace ivx::audio::wire
