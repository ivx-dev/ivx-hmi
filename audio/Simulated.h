#pragma once

// The simulated backend (IVX-AUD step 2): a graph of stream nodes and a default
// sink with the four AUD properties, driven by tests. Commands are queued by
// apply() and confirmed by pump(), so a test sees the state between a decision
// and its enforcement. Faults: a held queue, a failing or a silently dropped
// command, a second writer, a backend restart, a stale confirmation.

#include "Backend.h"
#include <deque>
#include <map>
#include <set>

namespace ivx::audio {

class SimulatedBackend : public Backend {
public:
    void attach(BackendEvents& events) { events_ = &events; }

    // A new incarnation: a new epoch, queued commands lost, the graph kept,
    // and restarted() with the whole snapshot.
    uint64_t start();
    uint64_t epoch() const { return epoch_; }

    void apply(const Command& command) override;
    size_t pump();                    // confirm queued commands, in order; returns how many
    void hold(bool on) { hold_ = on; }
    size_t queued() const { return queue_.size(); }
    void failNext(uint64_t node, Property p) { fail_.insert({node, p}); }
    void dropNext(uint64_t node, Property p) { drop_.insert({node, p}); }

    uint64_t addStream(StreamInfo info);  // serial assigned if 0; appeared()
    void removeStream(uint64_t node);
    void setRunning(uint64_t node, bool running);
    void ownVolume(uint64_t node, double volume);  // the client's own
    void write(uint64_t node, Property p, double value);  // another writer: observed()
    double value(uint64_t node, Property p) const;
    void preset(uint64_t node, Property p, double v) { values_[{node, p}] = v; }  // no event
    bool has(uint64_t node) const { return streams_.count(node) > 0; }

    std::vector<Command> log;  // every command received
    size_t stale = 0;          // commands for an earlier epoch, dropped

private:
    BackendEvents* events_ = nullptr;
    uint64_t epoch_ = 0, nextSerial_ = 100;
    bool hold_ = false;
    std::deque<Command> queue_;
    std::map<uint64_t, StreamInfo> streams_;
    std::map<std::pair<uint64_t, Property>, double> values_{
        {{MasterNode, Property::MasterGain}, 0.5}, {{MasterNode, Property::MasterMute}, 0}};
    std::set<std::pair<uint64_t, Property>> fail_, drop_;
};

}  // namespace ivx::audio
