// The process of a plugin whose page plays, as plugins/common/PageSound.h makes it. For node.cpp, over stdin and stdout.
//   page-plugin ID
//   playing | paused | stopped     -> "turn N" (PageSound::Turn) once done. It waits 3 s for a page that says nothing, not 30
//   say play | say pause | say stop            as they come
#include "PageSound.h"
#include "lib/AudioPort.hh"

#include "TimerService.hh"
#include "TipcMux.hh"

#include <iostream>
#include <string_view>

#ifndef THEIA_CODEC_system_ivxaudio_FocusDecision
#define THEIA_CODEC_system_ivxaudio_FocusDecision
THEIA_DECLARE_REMOTE_CODEC(system_ivxaudio_FocusDecision)
#endif

using namespace system_ivxaudio;
namespace rt = ::theia::runtime;

struct None {};
class Films : public rt::GenServer<Films, None> {
public:
    using Audio = rt::RemoteRef<AudioPort, AudioPort::kTipcType, AudioPort::kTipcInstance>;
    static constexpr const char* kNodeName = "films";
    static constexpr uint32_t kTipcInstance = 0;  // not this one: the id is given
    explicit Films(uint32_t id) : sound(*this, "pg", [](ivx::plugin::PageWord w) {
        std::puts(w == ivx::plugin::PageWord::Play ? "say play" : w == ivx::plugin::PageWord::Pause ? "say pause" : "say stop");
        std::fflush(stdout);
    }, id, std::chrono::seconds(3)) {}
    using GenServer::handle_cast;
    void handle_cast(const FocusDecision& d, None&) { sound.decided(d); }
    void handle_info(const char* info, None&) {
        const std::string_view what = info;
        if (what == "tick") {
            sound.tick();
            rt::process_timers().send_after(200, *this, "tick");
            return;
        }
        if (what.substr(0, 5) == "down:") return sound.gone();
        if (what == "playing") sound.playing();
        else if (what == "paused") sound.paused();
        else if (what == "stopped") sound.stopped();
        std::printf("turn %d\n", int(sound.turn()));
        std::fflush(stdout);
    }
    ivx::plugin::PageSound<Films, Audio> sound;
};

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const auto id = uint32_t(std::strtoul(argv[1], nullptr, 10));
    rt::TipcMux mux;
    rt::set_process_mux(&mux);
    rt::TimerService timers;
    rt::set_process_timers(&timers);
    Films node(id);
    auto* bound = mux.bind_node(node, 0xd0495301, id);
    if (!bound) return 3;
    mux.register_cast<FocusDecision>(bound, node);
    mux.start();
    node.start();
    rt::post_info(node, "tick");
    std::puts("ready");
    std::fflush(stdout);
    for (std::string line; std::getline(std::cin, line);) rt::post_info(node, line.c_str());
    std::_Exit(0);
}
