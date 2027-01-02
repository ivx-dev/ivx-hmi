#pragma once

#include "Audio.h"
#include "Capture.h"
#include <QElapsedTimer>
#include <QObject>
#include <QSocketNotifier>
#include <QTimer>
#include <functional>
#include <memory>

namespace ivx::audio {

// Who may hear the microphone (audio/Capture.h), on the service's event loop. ivx-audiod has it with --audio-capture and
// nowhere else. The person's mute, and that somebody has to be turned to first, outlive the service in `keptIn`: a file
// that cannot be read says that nobody may hear before that.
class CaptureService : public QObject {
    Q_OBJECT

public:
    // Every service of the config whose role is the assistant's may hear its name and what is said to it.
    CaptureService(const Config& config, const QString& keptIn, std::function<void(const QString&)> note,
                   bool simulated = false, QObject* parent = nullptr);
    ~CaptureService() override;

    Capture& capture() { return *capture_; }
    const CaptureState& state() const { return capture_->state(); }
    struct Simulated;                                      // a microphone of no graph: each command is carried out at once
    Simulated* simulated() const { return simulated_; }
    void settle();  // after a call on capture(): what follows from it is kept and told

signals:
    void delivered(const ivx::audio::CaptureEvent& event);
    void changed();

private:
    struct SteadyClock : Clock {
        QElapsedTimer timer;
        SteadyClock() { timer.start(); }
        Millis now() const override { return Millis(timer.elapsed()) + 1000; }
    };
    std::optional<Capture::Kept> read() const;
    void write();

    std::function<void(const QString&)> note_;
    QString keptIn_;
    SteadyClock clock_;
    std::unique_ptr<Microphone> microphone_;
    Simulated* simulated_ = nullptr;
    class CaptureGraph* graph_ = nullptr;
    std::unique_ptr<Capture> capture_;
    std::unique_ptr<QSocketNotifier> readable_;
    QTimer tick_;
    CaptureState told_;
    Capture::Kept kept_;  // what is in the file
};

struct CaptureService::Simulated : Microphone {
    QObject* loop = nullptr;
    Capture* capture = nullptr;
    std::set<RouteId> live;
    void open(RouteId route, const std::string&) override;
    void close(RouteId route) override;
    void closeAll() override;
};

}  // namespace ivx::audio
