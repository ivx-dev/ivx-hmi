#pragma once

#include "PipeWire.h"
#include "Policy.h"
#include "Random.h"
#include "Simulated.h"
#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <functional>
#include <memory>

namespace ivx::audio {

// AUD: the policy core and its backend on one event loop. ivx-audiod runs it and
// serves it on the port; the System UI runs one itself only in host tests. The
// backend is chosen by name: "pipewire" (the live graph) or "simulated" (no audio
// at all, and it says so). An unknown name leaves AUD without a backend: nothing
// is granted, and error() says why. The service epoch differs per start.
class AudioService : public QObject {
    Q_OBJECT

public:
    // epoch 0: a fresh random one. trace: every event, command and confirmation.
    AudioService(const QString& backend, Config config, uint64_t epoch = 0,
                 std::function<void(const QString&)> trace = {}, QObject* parent = nullptr);
    ~AudioService() override;

    Policy& policy() { return policy_; }
    const Policy& policy() const { return policy_; }
    SimulatedBackend* simulated() const { return sim_.get(); }  // null unless simulated
    PipeWireBackend* pipewire() const { return pw_.get(); }     // null unless pipewire
    QString backendName() const { return backendName_; }
    QString error() const;  // why there is no audio graph, if there is none
    // What the phone's link is in, as told by the node port: here for the System UI's snapshot, whether or not anybody
    // decides about the microphone.
    CallPhase callPhase() const { return callPhase_; }
    void callPhase(CallPhase phase);
    void note(const QString& line) const { if (trace_) trace_(line); }

signals:  // from inside a call on policy(), or from the event loop
    void published(const ivx::audio::Snapshot& snapshot);
    void delivered(const ivx::audio::FocusEvent& event);

private:
    struct SteadyClock : Clock {
        QElapsedTimer timer;
        SteadyClock() { timer.start(); }
        Millis now() const override { return Millis(timer.elapsed()) + 1000; }
    };
    // The backend as AUD sees it: every command traced, confirmations pumped from
    // the event loop (never from inside apply()).
    struct Tracing : Backend, BackendEvents {
        AudioService& host;
        explicit Tracing(AudioService& h) : host(h) {}
        void apply(const Command& c) override;
        void applied(uint64_t epoch, uint64_t request, double value) override;
        void failed(uint64_t epoch, uint64_t request, const std::string& why) override;
        void observed(uint64_t epoch, const PropertyValue& value) override;
        void appeared(uint64_t epoch, const StreamInfo& stream) override;
        void gone(uint64_t epoch, uint64_t node) override;
        void running(uint64_t epoch, uint64_t node, bool running) override;
        void restarted(uint64_t epoch, const BackendSnapshot& snapshot) override;
    };

    void deliver(const FocusEvent& event);
    void schedulePump();

    std::function<void(const QString&)> trace_;
    SteadyClock clock_;
    RandomEntropy entropy_;
    std::unique_ptr<SimulatedBackend> sim_;
    std::unique_ptr<PipeWireBackend> pw_;
    QString backendName_, error_;
    Tracing tracing_{*this};
    Policy policy_;
    QTimer tick_;
    bool pumpQueued_ = false;
    CallPhase callPhase_ = CallPhase::None;
};

}  // namespace ivx::audio
