#include "CaptureService.h"
#include "CaptureGraph.h"
#include "Wire.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace ivx::audio {

// Its answers come from the event loop, as a graph's do.
void CaptureService::Simulated::open(RouteId route, const std::string&) {
    QMetaObject::invokeMethod(loop, [this, route] { live.insert(route); capture->opened(route); }, Qt::QueuedConnection);
}
void CaptureService::Simulated::close(RouteId route) {
    QMetaObject::invokeMethod(loop, [this, route] { live.erase(route); capture->closed(route); }, Qt::QueuedConnection);
}
void CaptureService::Simulated::closeAll() {
    QMetaObject::invokeMethod(loop, [this] { live.clear(); capture->allClosed(); }, Qt::QueuedConnection);
}

CaptureService::CaptureService(const Config& config, const QString& keptIn, std::function<void(const QString&)> note,
                               bool simulated, QObject* parent)
    : QObject(parent), note_(std::move(note)), keptIn_(keptIn) {
    CaptureConfig rules;
    std::map<std::string, std::string> units;
    for (const auto& [name, service] : config.services) {
        if (service.role != "nina_tts") continue;
        rules.allowed[name] = {Purpose::Wake, Purpose::Speech};
        rules.standing.insert(name);
        units[name] = service.unit;
    }
    if (simulated) {
        auto microphone = std::make_unique<Simulated>();
        simulated_ = microphone.get();
        simulated_->loop = this;
        microphone_ = std::move(microphone);
    } else {
        auto graph = std::make_unique<CaptureGraph>(units, clock_, [this](const std::string& line) { note_(QString::fromStdString(line)); });
        graph_ = graph.get();
        microphone_ = std::move(graph);
    }
    capture_ = std::make_unique<Capture>(rules, *microphone_, clock_, [this](const CaptureEvent& e) {
        note_(QString("capture.%1 %2 route=%3 %4").arg(e.what == CaptureEvent::Granted ? "granted" : "ended",
              QString::fromStdString(e.app)).arg(e.route).arg(wire::text(e.why)));
        emit delivered(e);
    }, read());
    if (simulated_) simulated_->capture = capture_.get();
    told_ = state();
    kept_ = capture_->kept();
    if (graph_) {
        graph_->attach(*capture_);
        if (graph_->fd() < 0) note_("capture: PipeWire could not be set up: nobody hears");
        else {
            readable_ = std::make_unique<QSocketNotifier>(graph_->fd(), QSocketNotifier::Read);
            connect(readable_.get(), &QSocketNotifier::activated, this, [this] { graph_->dispatch(); settle(); });
        }
    }
    connect(&tick_, &QTimer::timeout, this, [this] {
        if (graph_) graph_->tick();
        capture_->tick();
        settle();
    });
    tick_.start(100);
}

CaptureService::~CaptureService() {
    disconnect();
    readable_.reset();
}

std::optional<Capture::Kept> CaptureService::read() const {
    QFile file(keptIn_);
    if (!file.exists()) return std::nullopt;
    Capture::Kept kept;
    const auto text = file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
    if (!text["muted"].isBool() || !text["activated"].isArray()) {
        note_("capture: " + keptIn_ + " cannot be read: nobody hears until turned to");
        return kept;
    }
    kept.muted = text["muted"].toBool();
    for (const auto& app : text["activated"].toArray()) kept.activated.insert(app.toString().toStdString());
    for (const auto& app : text["asleep"].toArray()) kept.asleep.insert(app.toString().toStdString());  // an older file has none
    return kept;
}

void CaptureService::write() {
    QJsonArray activated, asleep;
    for (const auto& app : kept_.activated) activated.append(QString::fromStdString(app));
    for (const auto& app : kept_.asleep) asleep.append(QString::fromStdString(app));
    QSaveFile file(keptIn_);
    const auto text = QJsonDocument(QJsonObject{{"muted", kept_.muted}, {"activated", activated}, {"asleep", asleep}}).toJson(QJsonDocument::Compact);
    if (!file.open(QIODevice::WriteOnly) || file.write(text) != text.size() || !file.commit())
        note_("capture: " + keptIn_ + " cannot be written: " + file.errorString());
}

void CaptureService::settle() {
    if (const auto kept = capture_->kept(); !(kept == kept_)) {
        kept_ = kept;
        write();
    }
    if (state() == told_) return;
    told_ = state();
    emit changed();
}

}  // namespace ivx::audio
