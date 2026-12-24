#pragma once

#include "TipcTopology.hh"

#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace ivx::plugin {

// The name of this start of the process: another one is another process.
std::string newStart();

struct Identity {
    uint32_t id;  // the plugin's, and its node's instance (ivx manifests/addresses.yaml)
    std::string name, start, version;
    std::string model;  // of nina/messages.binpb and bounds.options (bazel/plugin.bzl); Nina refuses another one's
};

enum class Peer { Core, Nina };  // the ledger's roles ivi-core and nina-port

// Says to a peer that this plugin is there, each time the peer's address appears, until
// it is answered. On a thread of its own, one for each peer: one that hangs holds up
// nothing of the plugin's, and nothing of the other's. When Nina does not take the plugin,
// IVI Core is told why, in her words: it is on the Plugins card.
class Attach {
public:
    Attach(Peer peer, Identity me);
    ~Attach();

    // The state has this revision now. For Nina, who is told that it changed and asks
    // what it is; the views have the plugin's own event. Never waits.
    void changed(uint64_t revision);

private:
    struct Nina;  // the connection to her

    void run();
    int attach(std::string* why);  // ms until the next try; 0: attached. Why: the peer's no, for a person
    void again();                  // attaches once more, to the same peer
    static void heard(const std::string& why);  // from Nina, for IVI Core; empty: she takes it, or is not there
    bool tell(uint64_t revision);

    const Peer peer_;
    const Identity me_;
    std::unique_ptr<Nina> nina_;  // the thread's
    ::theia::runtime::TipcTopology there_;
    std::mutex mutex_;
    std::condition_variable changed_;
    bool present_ = false, due_ = false, closing_ = false, attached_ = false;
    uint64_t revision_ = 0, told_ = 0;
    bool refused_ = false;  // said once
    std::thread thread_;
};

}  // namespace ivx::plugin
