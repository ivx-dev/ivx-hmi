#pragma once

#include "AudioLink.h"
#include "AudioService.h"
#include "Experience.h"
#include <QElapsedTimer>
#include <QObject>
#include <QStringList>
#include <functional>
#include <memory>

namespace ivx::ui {

namespace exp = ivx::experience;

// The System UI's side of AUD. By name at start:
//   "service"    a client of ivx-audiod (audiod/README.md): the product. The service
//                holds the policy and the leases, so the sound goes on without us.
//   "simulated"  AUD in this process on the simulated backend, for host tests; the
//                top bar says so. "pipewire" is the same on the live graph, until
//                every image has the service.
// Another name leaves AUD without a backend: nothing is granted, `error` says why.
//   - L7 submits master volume and mute directly (setVolume/setMute), under the
//     control binding; L8 does not relay them.
//   - AUD publishes confirmed audio state to L8 (Experience::audio) and to L7
//     (the properties below: confirmed base gain and mute, never the ducked gain).
//   - L8's activity context comes back as an observation only (observe()).
// Nothing here decides anything about audio: AUD does. L8 and AUD keep their
// own revisions; nothing compares them.
class AudioHost : public QObject {
    Q_OBJECT
    Q_PROPERTY(double baseGain READ baseGain NOTIFY changed FINAL)  // confirmed master gain
    Q_PROPERTY(bool muted READ muted NOTIFY changed FINAL)          // confirmed master mute
    Q_PROPERTY(bool degraded READ degraded NOTIFY changed FINAL)
    Q_PROPERTY(QString backend READ backendName NOTIFY changed FINAL)  // "pipewire", "simulated" or "none"
    Q_PROPERTY(QString error READ error NOTIFY changed FINAL)

public:
    // socket: the service's port, for "service".
    explicit AudioHost(const QString& backend = "simulated", const QString& socket = {}, QObject* parent = nullptr);

    // AUD in this process; not for "service".
    audio::Policy& policy() { return service_->policy(); }
    audio::SimulatedBackend* simulated() { return service_ ? service_->simulated() : nullptr; }
    audio::PipeWireBackend* pipewire() { return service_ ? service_->pipewire() : nullptr; }
    const audio::Snapshot& snapshot() const { return snapshot_; }

    double baseGain() const { return snapshot_.baseGain; }
    bool muted() const { return snapshot_.userMute; }
    bool degraded() const { return snapshot_.degraded; }
    QString backendName() const { return service_ ? service_->backendName() : backendName_; }
    QString error() const;  // why there is no audio graph, if there is none

    // L7 -> AUD (AudioControlIntent) under the binding L7 has applied. The result
    // is AUD's reason (from the service: whether it was sent; a refusal is traced);
    // the property changes only when the backend confirms.
    Q_INVOKABLE int setVolume(double gain);
    Q_INVOKABLE int stepVolume(int steps);  // relative, from where AUD is taking it
    Q_INVOKABLE int setMute(bool mute);

    // Who may hear the microphone: the service decides, when it was started with --audio-capture; without that it says
    // nothing of it, `capture` is empty and neither of the two is sent. It has: device, muted, hearing, activated, stuck.
    const QJsonObject& capture() const { return capture_; }
    // False: not sent. What came of it is in `capture`. No screen has a switch for it yet.
    Q_INVOKABLE bool muteMicrophone(bool mute);
    // The person has turned to this assistant: her orb was tapped, or the keyboard's voice key. She may ask to hear again
    // after a call, a mute or the loss of the device. Only a hand on our own screen says so, never she.
    bool turnedTo(const QString& stream);

    void applyBinding(const audio::Binding& binding) { binding_ = binding; }
    const audio::Binding& appliedBinding() const { return binding_; }

    // The L8 link. Connecting sends a full snapshot (reconciliation without
    // replay); nullptr models L8 being unavailable. AUD runs the same either way.
    void setExperience(exp::Experience* experience);
    // L8 -> AUD: the activity context, from L8's projection (observation only).
    void observe(const exp::Projection& projection);

    // Clients of AUD (the functional adapters) receive their focus events here.
    using FocusListener = std::function<void(const audio::FocusEvent&)>;
    void listen(FocusListener listener) { listeners_.push_back(std::move(listener)); }

    // The correlated event trace: AUD focus events, backend commands and their
    // confirmations, observations sent to L8, context and control from L7/L8.
    const QStringList& trace() const { return trace_; }
    void note(const QString& line);
    uint64_t observationsSent() const { return sent_; }

signals:
    void changed();
    void focus(const ivx::audio::FocusEvent& event);

private:
    void published(const audio::Snapshot& snapshot, bool full = false);
    void delivered(const audio::FocusEvent& event);
    void received(const QJsonObject& packet);  // from the service
    void away();
    int control(QJsonObject intent);
    void context();
    exp::AudioObservation observation(bool full) const;

    QElapsedTimer clock_;
    QStringList trace_;
    std::unique_ptr<audio::AudioService> service_;  // in this process, or
    std::unique_ptr<AudioLink> link_;               // ivx-audiod's port
    bool linked_ = false;                           // its state has been read on this connection
    QString backendName_ = "none", error_;          // as the service says
    audio::Snapshot snapshot_;
    QJsonObject capture_;                           // as the service says; empty: it does not
    audio::Binding binding_;
    exp::Experience* experience_ = nullptr;
    audio::ActivityContext context_;
    std::vector<FocusListener> listeners_;
    uint64_t sent_ = 0;
};

}  // namespace ivx::ui
