#include "Simulated.h"

namespace ivx::audio {

uint64_t SimulatedBackend::start() {
    ++epoch_;
    queue_.clear();
    BackendSnapshot snap;
    for (const auto& [node, info] : streams_) {
        StreamInfo s = info;
        s.gain = value(node, Property::StreamGain);
        s.muted = value(node, Property::StreamMute) > 0.5;
        snap.streams.push_back(s);
    }
    snap.values = {{MasterNode, Property::MasterGain, value(MasterNode, Property::MasterGain)},
                   {MasterNode, Property::MasterMute, value(MasterNode, Property::MasterMute)}};
    if (events_) events_->restarted(epoch_, snap);
    return epoch_;
}

void SimulatedBackend::apply(const Command& command) {
    log.push_back(command);  // never calls back: confirmations come from pump()
    queue_.push_back(command);
}

size_t SimulatedBackend::pump() {
    size_t n = 0;
    while (!hold_ && !queue_.empty()) {
        const Command c = queue_.front();
        queue_.pop_front();
        ++n;
        if (c.epoch != epoch_) {
            ++stale;
            continue;
        }
        const std::pair<uint64_t, Property> key{c.node, c.property};
        if (drop_.erase(key)) continue;
        if (fail_.erase(key) || (c.node != MasterNode && !streams_.count(c.node))) {
            if (events_) events_->failed(epoch_, c.request, "simulated failure");
            continue;
        }
        values_[key] = c.value;
        if (events_) events_->applied(epoch_, c.request, value(c.node, c.property));
    }
    return n;
}

uint64_t SimulatedBackend::addStream(StreamInfo info) {
    if (!info.node) info.node = ++nextSerial_;  // serials are never reused, unlike ids
    streams_[info.node] = info;
    values_[{info.node, Property::StreamGain}] = info.gain;
    values_[{info.node, Property::StreamMute}] = info.muted ? 1 : 0;
    if (events_) events_->appeared(epoch_, info);
    return info.node;
}

void SimulatedBackend::removeStream(uint64_t node) {
    streams_.erase(node);
    values_.erase({node, Property::StreamGain});
    values_.erase({node, Property::StreamMute});
    if (events_) events_->gone(epoch_, node);
}

void SimulatedBackend::setRunning(uint64_t node, bool running) {
    streams_.at(node).running = running;
    if (events_) events_->running(epoch_, node, running);
}

void SimulatedBackend::ownVolume(uint64_t node, double volume) {
    streams_.at(node).own = volume;
    if (events_) events_->ownVolume(epoch_, node, volume);
}

void SimulatedBackend::write(uint64_t node, Property p, double v) {
    values_[{node, p}] = v;
    if (events_) events_->observed(epoch_, {node, p, v});
}

double SimulatedBackend::value(uint64_t node, Property p) const {
    const auto it = values_.find({node, p});
    return it == values_.end() ? 0 : it->second;
}

}  // namespace ivx::audio
