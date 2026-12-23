#pragma once

#include "TipcTopology.hh"

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

namespace ivx::plugin {

// The name of this start of the process: another one is another process.
std::string newStart();

struct Identity {
    uint32_t id;  // the plugin's, and its node's instance (ivx manifests/addresses.yaml)
    std::string name, start, version, model;
};

// Says to IVI Core that this plugin is there, each time IVI Core's address appears,
// until it is answered. On a thread of its own: an IVI Core that hangs holds up
// nothing of the plugin's.
class Attach {
public:
    explicit Attach(Identity me);
    ~Attach();

private:
    void run();
    int once();  // ms until the next try; 0: attached

    const Identity me_;
    ::theia::runtime::TipcTopology core_;
    std::mutex mutex_;
    std::condition_variable changed_;
    bool present_ = false, due_ = false, closing_ = false;
    bool refused_ = false;  // said once
    std::thread thread_;
};

}  // namespace ivx::plugin
