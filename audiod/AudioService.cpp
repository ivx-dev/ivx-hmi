#include "AudioService.h"

namespace ivx::audio {

AudioService::AudioService(const QString& backend, Config config, uint64_t epoch,
                           std::function<void(const QString&)> trace, QObject* parent)
    : QObject(parent),
      trace_(std::move(trace)),
      sim_(backend == "simulated" ? std::make_unique<SimulatedBackend>() : nullptr),
      pw_(backend == "pipewire" ? std::make_unique<PipeWireBackend>() : nullptr),
      backendName_(sim_ ? "simulated" : pw_ ? "pipewire" : "none"),
      error_(sim_ || pw_ ? QString() : QString("unknown audio backend \"%1\"").arg(backend)),
      policy_(std::move(config), tracing_, clock_, entropy_, epoch ? epoch : (entropy_.next() >> 12) | 1) {
    policy_.connect([this](const FocusEvent& e) { deliver(e); }, [this](const Snapshot& s) { emit published(s); });
    note(QString("aud.start epoch=%1 backend=%2%3").arg(policy_.epoch()).arg(backendName_)
             .arg(sim_ ? " (SIMULATED: no audio graph)" : pw_ ? "" : " (" + error_ + ")"));
    if (pw_) {
        pw_->attach(tracing_);
        pw_->onUnmarked([](const StreamInfo& s) {  // a fault of the image: a stream may have been heard
            qWarning("ivx-audiod: stream %llu (%s) came without the session manager's mark (hook ivx/mute-new-streams)",
                     static_cast<unsigned long long>(s.node), s.app.c_str());
        });
        pw_->onUnmarkedCall([](const std::string& name) {  // a fault of the image: this one is not the service's to set
            qWarning("ivx-audiod: call node %s came without the session manager's mark: its mute is left alone", name.c_str());
        });
        pw_->onMarks([](bool there) {
            if (there)
                qWarning("ivx-audiod: the session manager's marks (ivx-aud) are back; streams from before have none");
            else
                qWarning("ivx-audiod: the session manager's marks (ivx-aud) are gone: it stopped or restarts");
        });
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

AudioService::~AudioService() {
    pw_.reset();  // stop PipeWire's thread before what it posts to goes away
}

QString AudioService::error() const {
    if (!error_.isEmpty() || !pw_ || pw_->connected()) return error_;
    const auto e = pw_->error();
    return e.empty() ? QString("connecting to PipeWire") : QString::fromStdString(e);
}

void AudioService::callPhase(CallPhase phase) {
    if (phase == callPhase_) return;
    callPhase_ = phase;
    emit published(policy_.snapshot());
}

void AudioService::schedulePump() {
    if (pumpQueued_) return;
    pumpQueued_ = true;
    QTimer::singleShot(0, this, [this] {
        pumpQueued_ = false;
        if (sim_) while (sim_->pump()) {}
        if (pw_) while (pw_->pump()) {}
    });
}

// ---- The backend, traced.

void AudioService::Tracing::apply(const Command& c) {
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

void AudioService::Tracing::applied(uint64_t epoch, uint64_t request, double value) {
    host.note(QString("backend.confirmed req=%1 value=%2").arg(request).arg(value, 0, 'f', 4));
    host.policy_.applied(epoch, request, value);
}

void AudioService::Tracing::failed(uint64_t epoch, uint64_t request, const std::string& why) {
    host.note(QString("backend.failed req=%1 %2").arg(request).arg(QString::fromStdString(why)));
    host.policy_.failed(epoch, request, why);
}

void AudioService::Tracing::observed(uint64_t epoch, const PropertyValue& v) {
    host.note(QString("backend.observed node=%1 %2=%3").arg(v.node).arg(name(v.property)).arg(v.value, 0, 'f', 4));
    host.policy_.observed(epoch, v);
}

void AudioService::Tracing::appeared(uint64_t epoch, const StreamInfo& s) {
    host.note(QString("backend.stream node=%1 pid=%2 app=%3").arg(s.node).arg(s.pid).arg(QString::fromStdString(s.app)));
    host.policy_.appeared(epoch, s);
    // The unit and the role it named, nothing of the stream's own: a part told apart by media.role does not take it.
    if (const auto role = host.policy_.undeclared(s))
        host.note(QString("aud.undeclared unit=%1 role=%2: not a role of its part, it stays muted")
                      .arg(QString::fromStdString(s.unit), role->empty() ? QString("none") : QString::fromStdString(*role)));
}

void AudioService::Tracing::gone(uint64_t epoch, uint64_t node) {
    host.note(QString("backend.gone node=%1").arg(node));
    host.policy_.gone(epoch, node);
}

void AudioService::Tracing::running(uint64_t epoch, uint64_t node, bool running) {
    host.note(QString("backend.running node=%1 %2").arg(node).arg(running));
    host.policy_.running(epoch, node, running);
}

void AudioService::Tracing::restarted(uint64_t epoch, const BackendSnapshot& snapshot) {
    host.note(QString("backend.restarted epoch=%1 streams=%2").arg(epoch).arg(snapshot.streams.size()));
    host.policy_.restarted(epoch, snapshot);
}

void AudioService::deliver(const FocusEvent& e) {
    note(QString("aud.focus rev=%1 lease=%2 stream=%3 %4 %5 reason=%6 corr=%7%8")
             .arg(e.revision).arg(e.lease).arg(e.stream).arg(name(e.state)).arg(name(e.notice))
             .arg(name(e.reason)).arg(e.correlation).arg(e.resume ? " resume" : ""));
    emit delivered(e);
}

}  // namespace ivx::audio
