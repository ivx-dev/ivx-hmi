// What the FM radio's node holds. The radio itself is //fm, which knows no Theia.
#pragma once

#include "lib/FmRadioPlugin_netgraph.hh"

#include "Attach.h"
#include "Fm.h"
#include "ProfileSettings.h"
#include "StandIn.h"
#include "lib/fm_radio_codecs.hh"

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>

namespace system_fm_radio {

class FmRadioPlugin;

// The audio service, as the web radio asks it: each call bounded.
class Turn : public ivx::fm::Audio {
public:
    Turn(FmRadioPlugin& node, std::string start) : node_(node), start_(std::move(start)) {}
    ivx::fm::Asked request() override;
    bool renew(uint64_t lease) override;
    void release(uint64_t lease) override;
    void intent(ivx::fm::Intent intent) override;
    void gone() { audio_.reset(); }

private:
    template <class M> M mine() const;

    FmRadioPlugin& node_;
    const std::string start_;
    std::unique_ptr<netgraph::AudioPortRef> audio_;
};

// One profile's presets as they are kept, in kHz: a number each in the settings file. 0: empty.
struct FmKept {
    char plan[16];
    uint32_t slot[ivx::fm::Presets];
};

struct FmRadioPluginState {
    std::string start;
    std::string tuner;  // what is in place of a receiver: "stand-in", or the receiver's port
    std::unique_ptr<ivx::fm::Tuner> device;
    ivx::fm::StandIn* standIn = nullptr;
    std::unique_ptr<Turn> turn;
    std::unique_ptr<ivx::plugin::ProfileSettings<FmKept>> kept;
    uint64_t epoch = 0;                                       // the active profile's that it follows (plugins/profile)
    std::unique_ptr<netgraph::ProfilePluginRef> profileNode;  // none: not reached yet, or gone
    std::chrono::steady_clock::time_point profileTried{};     // its last try that found no node
    std::unique_ptr<ivx::fm::Fm> fm;
    std::unique_ptr<ivx::plugin::Attach> attach;
};

}  // namespace system_fm_radio

template <> struct ivx::plugin::SettingsOf<system_fm_radio::FmKept> {
    template <class M, class F> static void each(M& m, F&& f) {
        f("plan", m.plan, Text{"", false});
        static const char* const keys[] = {"slot1", "slot2", "slot3", "slot4", "slot5", "slot6"};
        for (int i = 0; i < ivx::fm::Presets; ++i) f(keys[i], m.slot[i], Number{0, 0, 108000, 0});
    }
};
