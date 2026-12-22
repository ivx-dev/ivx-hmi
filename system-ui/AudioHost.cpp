#include "AudioHost.h"

namespace ivx::ui {

using namespace ivx::audio;

AudioHost::AudioHost(const QString& backend, uint64_t epoch, QObject* parent)
    : QObject(parent),
      sim_(backend == "simulated" ? std::make_unique<SimulatedBackend>() : nullptr),
      pw_(backend == "pipewire" ? std::make_unique<PipeWireBackend>() : nullptr),
      backendName_(sim_ ? "simulated" : pw_ ? "pipewire" : "none"),
      error_(sim_ || pw_ ? QString() : QString("unknown audio backend \"%1\"").arg(backend)),
      policy_(Config::reference(), tracing_, clock_, entropy_, epoch ? epoch : (entropy_.next() >> 12) | 1) {
    binding_ = policy_.binding();  // the preapproved local control
    policy_.connect([this](const FocusEvent& e) { delivered(e); },
                    [this](const Snapshot& s) { published(s); });
    note(QString("aud.start epoch=%1 backend=%2%3").arg(policy_.epoch()).arg(backendName_)
             .arg(sim_ ? " (SIMULATED: no audio graph)" : pw_ ? "" : " (" + error_ + ")"));
    if (pw_) {
        pw_->attach(tracing_);
        // From PipeWire's thread: only post; events are delivered on this one.
        pw_->onWake([this] { QMetaObject::invokeMethod(this, [this] { schedulePump(); }, Qt::QueuedConnection); });
        if (!pw_->start()) error_ = QString::fromStdString(pw_->error());
    }
    if (sim_) {
        sim_->attach(tracing_);
        sim_->start();
        schedulePump();
    }
    tick_.setInterval(50);  // bounds and expiries are measured by AUD's clock; this only wakes it
    connect(&tick_, &QTimer::timeout, this, [this] {
        policy_.tick();
        if (sim_ && sim_->queued()) schedulePump();  // e.g. after a held queue is released
    });
    tick_.start();
}

AudioHost::~AudioHost() {
    pw_.reset();  // stop PipeWire's thread before what it posts to goes away
}

QString AudioHost::error() const {
    if (!error_.isEmpty() || !pw_ || pw_->connected()) return error_;
    const auto e = pw_->error();
    return e.empty() ? QString("connecting to PipeWire") : QString::fromStdString(e);
}

void AudioHost::note(const QString& line) {
    trace_ << QString("%1 %2").arg(clock_.now(), 7).arg(line);
}

void AudioHost::schedulePump() {
    if (pumpQueued_) return;
    pumpQueued_ = true;
    QTimer::singleShot(0, this, [this] {
        pumpQueued_ = false;
        if (sim_) while (sim_->pump()) {}
        if (pw_) while (pw_->pump()) {}
    });
}

// ---- The backend, traced.

void AudioHost::Tracing::apply(const Command& c) {
    host.note(QString("backend.command req=%1 node=%2 %3=%4 epoch=%5")
                  .arg(c.request).arg(c.node).arg(name(c.property)).arg(c.value, 0, 'f', 4).arg(c.epoch));
    if (host.pw_) {
        host.pw_->apply(c);  // confirmed later, from PipeWire's thread via pump()
        return;
    }
    if (!host.sim_) return;  // no backend: nothing is ever confirmed, nothing granted
    host.sim_->apply(c);
    host.schedulePump();
}

void AudioHost::Tracing::applied(uint64_t epoch, uint64_t request, double value) {
    host.note(QString("backend.confirmed req=%1 value=%2").arg(request).arg(value, 0, 'f', 4));
    host.policy_.applied(epoch, request, value);
}

void AudioHost::Tracing::failed(uint64_t epoch, uint64_t request, const std::string& why) {
    host.note(QString("backend.failed req=%1 %2").arg(request).arg(QString::fromStdString(why)));
    host.policy_.failed(epoch, request, why);
}

void AudioHost::Tracing::observed(uint64_t epoch, const PropertyValue& v) {
    host.note(QString("backend.observed node=%1 %2=%3").arg(v.node).arg(name(v.property)).arg(v.value, 0, 'f', 4));
    host.policy_.observed(epoch, v);
}

void AudioHost::Tracing::appeared(uint64_t epoch, const StreamInfo& s) {
    host.note(QString("backend.stream node=%1 pid=%2 app=%3").arg(s.node).arg(s.pid).arg(QString::fromStdString(s.app)));
    host.policy_.appeared(epoch, s);
}

void AudioHost::Tracing::gone(uint64_t epoch, uint64_t node) {
    host.note(QString("backend.gone node=%1").arg(node));
    host.policy_.gone(epoch, node);
}

void AudioHost::Tracing::running(uint64_t epoch, uint64_t node, bool running) {
    host.note(QString("backend.running node=%1 %2").arg(node).arg(running));
    host.policy_.running(epoch, node, running);
}

void AudioHost::Tracing::restarted(uint64_t epoch, const BackendSnapshot& snapshot) {
    host.note(QString("backend.restarted epoch=%1 streams=%2").arg(epoch).arg(snapshot.streams.size()));
    host.policy_.restarted(epoch, snapshot);
}

// ---- AUD -> clients, L8 and L7.

void AudioHost::delivered(const FocusEvent& e) {
    note(QString("aud.focus rev=%1 lease=%2 stream=%3 %4 %5 reason=%6 corr=%7%8")
             .arg(e.revision).arg(e.lease).arg(e.stream).arg(name(e.state)).arg(name(e.notice))
             .arg(name(e.reason)).arg(e.correlation).arg(e.resume ? " resume" : ""));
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

void AudioHost::published(const Snapshot& s) {
    snapshot_ = s;
    emit changed();
    if (!experience_) return;
    const auto o = observation(false);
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
    policy_.observeActivity(context_);
}

// ---- L7 -> AUD.

int AudioHost::setVolume(double gain) {
    const Reason r = policy_.setUserVolume(binding_, policy_.epoch(), gain);
    note(QString("l7.volume %1 binding=%2/%3 -> %4")
             .arg(gain, 0, 'f', 4).arg(QString::fromStdString(binding_.id)).arg(binding_.revision).arg(name(r)));
    return int(r);
}

int AudioHost::stepVolume(int steps) {
    const Reason r = policy_.stepUserVolume(binding_, policy_.epoch(), steps);
    note(QString("l7.volume.step %1 binding=%2/%3 -> %4")
             .arg(steps).arg(QString::fromStdString(binding_.id)).arg(binding_.revision).arg(name(r)));
    return int(r);
}

int AudioHost::setMute(bool mute) {
    const Reason r = policy_.setUserMute(binding_, policy_.epoch(), mute);
    note(QString("l7.mute %1 binding=%2/%3 -> %4")
             .arg(mute).arg(QString::fromStdString(binding_.id)).arg(binding_.revision).arg(name(r)));
    return int(r);
}

}  // namespace ivx::ui
