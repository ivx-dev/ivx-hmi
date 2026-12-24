#pragma once

#include "PluginNodes.h"
#include "system/ivx_plugin/ivx_plugin.pb.h"
#include "lib/KeyboardEar.hh"
#include "TipcMux.hh"
#include "TipcTopology.hh"

#include <condition_variable>
#include <mutex>
#include <thread>

namespace ivx {

// The voice key's road to Nina's core (keyboard/README.md): what the System UI asks of her hearing, and what she tells of it.
class HearingLink {
public:
    // Before the mux starts; both are called on threads of this.
    HearingLink(::theia::runtime::TipcMux& mux, std::function<void(const QString&, bool)> dictated, std::function<void(bool, const QString&)> dictation);
    ~HearingLink();
    void start();             // after it
    void quit();              // while it still runs; it is deleted when the mux has stopped
    void ask(Hearing wanted);  // returns at once; the last one asked counts

private:
    void run();
    bool say(Hearing wanted, QString* why);

    std::function<void(const QString&, bool)> dictated_;
    std::function<void(bool, const QString&)> dictation_;
    system_keyboard::KeyboardEar node_;
    ::theia::runtime::TipcTopology keeper_;  // of the groups: Theia's supervisor
    bool bound_ = false, started_ = false;
    std::mutex mutex_;
    std::condition_variable wake_;
    Hearing wanted_ = Hearing::Off;
    bool asked_ = false, stop_ = false;
    std::thread thread_;
};

}  // namespace ivx
