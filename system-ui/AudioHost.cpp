#include "AudioHost.h"
#include "Wire.h"

namespace ivx::ui {

using namespace ivx::audio;

AudioHost::AudioHost(const QString& backend, const QString& socket, QObject* parent) : QObject(parent) {
    clock_.start();
    if (backend == "service") {
        error_ = "no audio service";
        link_ = std::make_unique<AudioLink>(socket.isEmpty() ? QString(wire::Socket) : socket);
        connect(link_.get(), &AudioLink::opened, this, [this] { link_->send({{"op", "GetSnapshot"}}); });
        connect(link_.get(), &AudioLink::packet, this, &AudioHost::received);
        connect(link_.get(), &AudioLink::lost, this, &AudioHost::away);
        link_->open();
        return;
    }
    service_ = std::make_unique<AudioService>(backend, Config::reference(), 0, [this](const QString& line) { note(line); });
    connect(service_.get(), &AudioService::published, this, [this](const Snapshot& s) { published(s); });
    connect(service_.get(), &AudioService::delivered, this, &AudioHost::delivered);
    snapshot_ = policy().snapshot();
    binding_ = policy().binding();  // the preapproved local control
}

QString AudioHost::error() const { return service_ ? service_->error() : error_; }

void AudioHost::note(const QString& line) {
    trace_ << QString("%1 %2").arg(clock_.elapsed(), 7).arg(line);
}

// ---- The service's port.

void AudioHost::received(const QJsonObject& packet) {
    if (packet.contains("snapshot")) {
        backendName_ = packet["backend"].toString();
        capture_ = packet["capture"].toObject();
        error_ = packet["error"].toString();
        const bool first = !std::exchange(linked_, true);
        const auto s = wire::decode(packet["snapshot"].toObject());
        if (first) {
            note(QString("aud.link epoch=%1 backend=%2").arg(s.epoch).arg(backendName_));
            binding_ = s.binding;  // the preapproved local control
        }
        published(s, first);
        if (first && context_.revision) context();
    } else if (packet["event"] == "Refused") {
        error_ = "refused by the audio service";
        note("aud.refused");
        emit changed();
    } else if (const auto reason = packet["reason"].toString(); packet.contains("id") && reason != "None") {
        note("aud.answer " + reason);
    }
}

// The service has gone, and what it said with it: nobody holds confirmed focus, and
// the volume is the last one known. It is not ours to say that the sound has stopped.
void AudioHost::away() {
    if (!std::exchange(linked_, false)) return;
    note("aud.lost");
    backendName_ = "none";
    capture_ = {};
    error_ = "no audio service";
    auto s = snapshot_;
    s.streams.clear();
    s.leases.clear();
    published(s, true);
}

int AudioHost::control(QJsonObject intent) {
    intent["op"] = "AudioControlIntent";
    intent["binding"] = QJsonObject{{"id", QString::fromStdString(binding_.id)}, {"revision", qint64(binding_.revision)}};
    return int(linked_ && link_->send(intent) ? Reason::None : Reason::BackendFailed);
}

void AudioHost::context() {
    if (service_) return policy().observeActivity(context_);
    if (linked_)
        link_->send({{"op", "ActivityContextChanged"}, {"activity", QString::fromStdString(context_.activity)},
                     {"presentation", QString::fromStdString(context_.presentation)},
                     {"revision", qint64(context_.revision)}});
}

// ---- AUD -> clients, L8 and L7.

void AudioHost::delivered(const FocusEvent& e) {
    for (const auto& listener : listeners_) listener(e);
    emit focus(e);
}

exp::AudioObservation AudioHost::observation(bool full) const {
    exp::AudioObservation o;
    o.epoch = snapshot_.epoch;
    o.revision = snapshot_.revision;
    o.snapshot = full;
    o.baseGain = snapshot_.baseGain;
    o.userMute = snapshot_.userMute;
    o.degraded = snapshot_.degraded;
    for (const auto& v : snapshot_.streams) {
        bool active = false;
        for (const auto& l : snapshot_.leases) active = active || (l.stream == v.stream && l.state == LeaseState::Active);
        o.streams.push_back({v.app, v.role, active && !v.muted && v.effectiveGain > 0, v.effectiveGain});
    }
    return o;
}

void AudioHost::published(const Snapshot& s, bool full) {
    snapshot_ = s;
    emit changed();
    if (!experience_) return;
    const auto o = observation(full);
    QStringList audible;
    for (const auto& st : o.streams)
        if (st.audible) audible << QString::fromStdString(st.feature);
    note(QString("l8.audio rev=%1 base=%2 audible=[%3]").arg(o.revision).arg(o.baseGain, 0, 'f', 4).arg(audible.join(',')));
    ++sent_;
    experience_->audio(o);
}

void AudioHost::setExperience(exp::Experience* experience) {
    experience_ = experience;
    if (!experience_) {
        note("l8.link none (AUD continues alone)");
        return;
    }
    const auto o = observation(true);
    note(QString("l8.link connected: snapshot rev=%1").arg(o.revision));
    ++sent_;
    experience_->audio(o);
}

void AudioHost::observe(const exp::Projection& p) {
    const std::string presentation = p.appliedValid ? p.applied : std::string();
    if (p.activity == context_.activity && presentation == context_.presentation) return;  // nothing new
    context_ = {p.activity, 0, presentation, p.revision};
    note(QString("l8.context activity=%1 presentation=%2 l8rev=%3")
             .arg(QString::fromStdString(p.activity), QString::fromStdString(presentation)).arg(p.revision));
    context();
}

// ---- L7 -> AUD.

int AudioHost::setVolume(double gain) {
    const Reason r = link_ ? Reason(control({{"gain", gain}})) : policy().setUserVolume(binding_, policy().epoch(), gain);
    note(QString("l7.volume %1 binding=%2/%3 -> %4")
             .arg(gain, 0, 'f', 4).arg(QString::fromStdString(binding_.id)).arg(binding_.revision).arg(name(r)));
    return int(r);
}

int AudioHost::stepVolume(int steps) {
    const Reason r = link_ ? Reason(control({{"steps", steps}})) : policy().stepUserVolume(binding_, policy().epoch(), steps);
    note(QString("l7.volume.step %1 binding=%2/%3 -> %4")
             .arg(steps).arg(QString::fromStdString(binding_.id)).arg(binding_.revision).arg(name(r)));
    return int(r);
}

int AudioHost::setMute(bool mute) {
    const Reason r = link_ ? Reason(control({{"mute", mute}})) : policy().setUserMute(binding_, policy().epoch(), mute);
    note(QString("l7.mute %1 binding=%2/%3 -> %4")
             .arg(mute).arg(QString::fromStdString(binding_.id)).arg(binding_.revision).arg(name(r)));
    return int(r);
}

bool AudioHost::muteMicrophone(bool mute) {
    const bool sent = !capture_.isEmpty() && link_->send({{"op", "MicrophoneMute"}, {"mute", mute}});
    note(QString("l7.microphone mute=%1 %2").arg(mute).arg(sent ? "sent" : "not sent"));
    return sent;
}

bool AudioHost::turnedTo(const QString& stream) {
    if (capture_.isEmpty()) return false;
    const bool sent = link_->send({{"op", "AssistantActivated"}, {"stream", stream}});
    note(QString("l7.turned-to %1 %2").arg(stream, sent ? "sent" : "not sent"));
    return sent;
}

}  // namespace ivx::ui
