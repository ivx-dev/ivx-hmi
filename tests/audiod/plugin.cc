// A plugin's process as the audio service meets it: a node at the plugins' address
// with the plugin's id, which asks and is told. For node.cpp, over stdin and stdout.
//
//   audio-plugin ID START [--no-address]
//   request SERVICE MODE MS [ROLE] | renew LEASE | release LEASE | intent SERVICE INTENT | route SERVICE ROUTE [ROLE]
//   | mute SERVICE 0|1 [ROLE] | phase SERVICE PHASE LINK REVISION [ROLE]
//     -> "answer REASON LEASE STATE MUTED", or "none" when there was no answer
//   angles BEGAN ENDED    the same question; its answer's readings: "answer DEGREES@BEFORE ..."
//   heard BEGAN ENDED     Nina's question, of a turn that began and ended so many ms ago (0 0: no times at all)
//     -> "answer SEAT STAND_IN MS", or "none" within 100 ms, connecting included, as she waits
//   told REVISION LEASE STATE NOTICE REASON RESUME      as decisions come
// Modes, intents, states and reasons are the model's numbers (audiod/node/model).
#include "lib/AudioPort.hh"
#include "lib/SeatPort.hh"

#include "TipcMux.hh"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <mutex>
#include <sstream>

#ifndef THEIA_CODEC_system_ivxaudio_FocusDecision
#define THEIA_CODEC_system_ivxaudio_FocusDecision
THEIA_DECLARE_REMOTE_CODEC(system_ivxaudio_FocusDecision)
#endif

using namespace system_ivxaudio;
namespace rt = ::theia::runtime;

struct Nothing {};
class Plugin : public rt::GenServer<Plugin, Nothing> {
public:
    static constexpr const char* kNodeName = "plugin";
    using GenServer::handle_cast;
    void handle_cast(const FocusDecision& d, Nothing&) {
        std::printf("told %llu %llu %d %d %d %d\n", (unsigned long long)d.revision, (unsigned long long)d.lease, int(d.state),
                    int(d.notice), int(d.reason), int(d.resume));
        std::fflush(stdout);
    }
    void handle_info(const char*, Nothing&) {}
};

template <size_t N> void put(char (&to)[N], const std::string& from) { std::snprintf(to, N, "%s", from.c_str()); }

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    const auto id = uint32_t(std::strtoul(argv[1], nullptr, 10));
    const std::string start = argv[2][0] == '-' ? "" : argv[2];
    rt::TipcMux mux;
    rt::set_process_mux(&mux);
    Plugin node;
    if (argc == 3) {
        auto* bound = mux.bind_node(node, 0xd0495301, id);
        if (!bound) return 3;
        mux.register_cast<FocusDecision>(bound, node);
    }
    mux.start();
    node.start();
    using Audio = rt::RemoteRef<AudioPort, AudioPort::kTipcType, AudioPort::kTipcInstance>;
    std::unique_ptr<Audio> audio;
    const auto ask = [&](auto m) {
        m.plugin = id;
        put(m.start, start);
        for (int attempt = 0; attempt < 2; ++attempt) {  // the second for a service that has restarted
            if (!audio) {
                audio = std::make_unique<Audio>();
                if (!audio->connect(300)) break;
            }
            const auto r = rt::call<FocusAnswer>(*audio, m, 0, 1000);
            if (r.tag == rt::CallTag::Reply) {
                std::printf("answer %d %llu %d %d\n", int(r.reply.reason), (unsigned long long)r.reply.lease, int(r.reply.state),
                            int(r.reply.muted));
                std::fflush(stdout);
                return;
            }
            audio.reset();
        }
        audio.reset();
        std::puts("none");
        std::fflush(stdout);
    };
    // As her core asks: a connection for each question.
    const auto heard = [&](long long began, long long ended, bool angles) {
        const auto since = std::chrono::steady_clock::now();
        const auto spent = [&] { return int(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - since).count()); };
        const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(since.time_since_epoch()).count();  // CLOCK_MONOTONIC
        system_heard_from::HeardFrom m{};
        if (began || ended) m.begins = uint64_t(now - began), m.ends = uint64_t(now - ended);
        rt::RemoteRef<system_heard_from::SeatPort, system_heard_from::SeatPort::kTipcType, 0> seat;
        if (seat.connect(100)) {
            const auto r = rt::call<system_heard_from::HeardAnswer>(seat, m, 0, std::max(1, 100 - spent()));
            if (r.tag == rt::CallTag::Reply && angles) {
                std::printf("answer");
                for (pb_size_t i = 0; i < r.reply.readings_count; i++)
                    std::printf(" %u@%u", unsigned(r.reply.readings[i].degrees), unsigned(r.reply.readings[i].before_ms));
                std::puts("");
                std::fflush(stdout);
                return;
            }
            if (r.tag == rt::CallTag::Reply) {
                std::printf("answer %d %d %d\n", int(r.reply.seat), int(r.reply.stand_in), spent());
                std::fflush(stdout);
                return;
            }
        }
        std::puts("none");
        std::fflush(stdout);
    };
    std::puts("ready");
    std::fflush(stdout);
    for (std::string line; std::getline(std::cin, line);) {
        std::istringstream in(line);
        std::string what, service;
        in >> what;
        if (what == "request") {
            FocusRequest m{};
            int mode = 0;
            std::string role;
            in >> service >> mode >> m.duration_ms >> role;
            put(m.service, service);
            put(m.role, role);  // none: the part's only role, as an ask of before roles were named
            m.mode = decltype(m.mode)(mode);
            ask(m);
        } else if (what == "renew") {
            FocusRenew m{};
            in >> m.lease;
            ask(m);
        } else if (what == "release") {
            FocusRelease m{};
            in >> m.lease;
            ask(m);
        } else if (what == "heard" || what == "angles") {
            long long began = 0, ended = 0;
            in >> began >> ended;
            heard(began, ended, what == "angles");
        } else if (what == "route") {
            CallRouteAsk m{};
            int route = 0;
            std::string role;
            in >> service >> route >> role;
            put(m.service, service);
            put(m.role, role);
            m.route = decltype(m.route)(route);
            ask(m);
        } else if (what == "mute") {
            CallMuteAsk m{};
            int on = 0;
            std::string role;
            in >> service >> on >> role;
            put(m.service, service);
            put(m.role, role);
            m.on = on != 0;
            ask(m);
        } else if (what == "phase") {
            CallPhaseAsk m{};
            int phase = 0;
            std::string role;
            in >> service >> phase >> m.link >> m.revision >> role;
            put(m.service, service);
            put(m.role, role);
            m.phase = decltype(m.phase)(phase);
            ask(m);
        } else if (what == "intent") {
            FocusIntent m{};
            int intent = 0;
            in >> service >> intent;
            put(m.service, service);
            m.intent = decltype(m.intent)(intent);
            ask(m);
        }
    }
    audio.reset();
    mux.stop();
    node.stop();
}
