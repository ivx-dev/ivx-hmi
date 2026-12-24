#pragma once

#include "PluginNodes.h"

#include <condition_variable>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>

namespace ivx {

// What Theia's supervisor says of the plugins' processes, asked once a second. A plugin is found by its node's
// address, in which its id is, not by a name. While the supervisor does not answer, its last word stands: it is
// busy, or this process ends with it. The process's mux runs before this.
class SupervisorWatch {
public:
    using Processes = std::map<uint32_t, PluginProcess>;                      // by the plugin's id
    explicit SupervisorWatch(std::function<void(const Processes&)> changed);  // on a thread of its own
    ~SupervisorWatch();         // waits for a question that is out: two seconds at most
    void start(uint32_t id);    // a plugin's process again; what comes of it is told as any change

private:
    void ask();
    std::function<void(const Processes&)> changed_;
    Processes last_;                         // the thread's own, as is names_
    std::map<uint32_t, std::string> names_;  // the supervisor's names of the plugins' processes
    std::mutex mutex_;
    std::condition_variable wake_;
    std::set<uint32_t> wanted_;
    bool stop_ = false;
    std::thread thread_;
};

}  // namespace ivx
