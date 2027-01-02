// What the radio's node holds. The radio itself is //radio, which knows no Theia.
#pragma once

#include "lib/WebRadioPlugin_netgraph.hh"

#include "Attach.h"
#include "Get.h"
#include "Kept.h"
#include "Mpd.h"
#include "Radio.h"

#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

namespace system_web_radio {

class WebRadioPlugin;

// The radio's turn, asked of the audio service at its node (ivx-hmi audiod/README.md).
class Turn : public ivx::radio::Audio {
public:
    Turn(WebRadioPlugin& node, std::string start) : node_(node), start_(std::move(start)) {}
    ivx::radio::Asked request() override;
    bool renew(uint64_t lease) override;
    void release(uint64_t lease) override;
    void intent(ivx::radio::Intent intent) override;
    void gone() { audio_.reset(); }

private:
    template <class M> M mine() const;

    WebRadioPlugin& node_;
    const std::string start_;
    std::unique_ptr<netgraph::AudioPortRef> audio_;
};

struct WebRadioPluginState {
    std::string start;
    std::unique_ptr<Turn> turn;
    std::unique_ptr<ivx::plugin::Kept> kept;
    std::unique_ptr<ivx::radio::Radio> radio;
    std::unique_ptr<ivx::plugin::Attach> core, nina;

    // What mpd says, from its thread to the node's.
    std::mutex mutex;
    std::deque<ivx::radio::Reading> heard;
    std::string directory = ivx::radio::Directory;
    std::deque<std::pair<std::string, ivx::net::Answer>> answers;  // the directory's, from its thread
    struct Sought {
        uint64_t number;  // Radio::asksDirectory's
        std::string words;
        ivx::net::Answer answer;
    };
    std::deque<Sought> sought;  // its answers for a play by name
    std::unique_ptr<ivx::net::Get> get;    // made at the first search
    std::unique_ptr<ivx::net::Get> probe;  // whether the net is there (Radio::asksNet): made at the first station that failed
    std::deque<bool> reach;                // its answers, from its thread
    std::unique_ptr<ivx::radio::Mpd> mpd;  // last: its thread ends before what it writes to
};

}  // namespace system_web_radio
