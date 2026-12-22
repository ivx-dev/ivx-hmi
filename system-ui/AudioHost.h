#pragma once

#include "Experience.h"
#include "Policy.h"
#include "Random.h"
#include "PipeWire.h"
#include "Simulated.h"
#include <QElapsedTimer>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <functional>
#include <memory>

namespace ivx::ui {

namespace exp = ivx::experience;

// The System UI host's typed in-process adapter for AUD (IVX-AUD §19.2, host
// SITL): the policy core and its backend on this event loop. The backend is
// chosen by name at start: "pipewire" (the live graph), or "simulated" (no
// audio at all, labelled so in `backend` and in the trace). An unknown name
// leaves AUD without a backend: nothing is granted, and `error` says why. The service epoch differs
// per start, so a restarted System UI's predecessor's tokens are stale.
//   - Functional adapters (fixtures in this increment) register and request focus
//     from AUD directly, through policy().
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
    Q_PROPERTY(QString backend READ backendName CONSTANT FINAL)    // "simulated", or "none"
    Q_PROPERTY(QString error READ error NOTIFY changed FINAL)

public:
    // epoch 0: a fresh random service epoch for this start.
    explicit AudioHost(const QString& backend = "simulated", uint64_t epoch = 0, QObject* parent = nullptr);
    ~AudioHost() override;

    audio::Policy& policy() { return policy_; }
    audio::SimulatedBackend* simulated() { return sim_.get(); }  // null unless simulated
    audio::PipeWireBackend* pipewire() { return pw_.get(); }     // null unless pipewire
    const audio::Snapshot& snapshot() const { return snapshot_; }

    double baseGain() const { return snapshot_.baseGain; }
    bool muted() const { return snapshot_.userMute; }
    bool degraded() const { return snapshot_.degraded; }
    QString backendName() const { return backendName_; }
    QString error() const;  // why there is no audio graph, if there is none

    // L7 -> AUD (AudioControlIntent) under the binding L7 has applied. The result
    // is AUD's reason; the property changes only when the backend confirms.
    Q_INVOKABLE int setVolume(double gain);
    Q_INVOKABLE int stepVolume(int steps);  // relative, from where AUD is taking it
    Q_INVOKABLE int setMute(bool mute);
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
    struct SteadyClock : audio::Clock {
        QElapsedTimer timer;
        SteadyClock() { timer.start(); }
        audio::Millis now() const override { return audio::Millis(timer.elapsed()) + 1000; }
    };
    // The backend as AUD sees it: every command traced, confirmations pumped from
    // the event loop (never from inside apply()).
    struct Tracing : audio::Backend, audio::BackendEvents {
        AudioHost& host;
        explicit Tracing(AudioHost& h) : host(h) {}
        void apply(const audio::Command& c) override;
        void applied(uint64_t epoch, uint64_t request, double value) override;
        void failed(uint64_t epoch, uint64_t request, const std::string& why) override;
        void observed(uint64_t epoch, const audio::PropertyValue& value) override;
        void appeared(uint64_t epoch, const audio::StreamInfo& stream) override;
        void gone(uint64_t epoch, uint64_t node) override;
        void running(uint64_t epoch, uint64_t node, bool running) override;
        void restarted(uint64_t epoch, const audio::BackendSnapshot& snapshot) override;
    };

    void published(const audio::Snapshot& snapshot);
    void delivered(const audio::FocusEvent& event);
    exp::AudioObservation observation(bool full) const;
    void schedulePump();

    SteadyClock clock_;
    audio::RandomEntropy entropy_;
    std::unique_ptr<audio::SimulatedBackend> sim_;
    std::unique_ptr<audio::PipeWireBackend> pw_;
    QString backendName_, error_;
    Tracing tracing_{*this};
    audio::Policy policy_;
    audio::Snapshot snapshot_;
    audio::Binding binding_;
    exp::Experience* experience_ = nullptr;
    audio::ActivityContext context_;
    std::vector<FocusListener> listeners_;
    QStringList trace_;
    QTimer tick_;
    bool pumpQueued_ = false;
    uint64_t sent_ = 0;
};

}  // namespace ivx::ui
