// aud-graph-check: AUD-EXP-P07 on a real graph (the AGL target, not the host).
//
// The AUD policy core and its PipeWire backend run against the target's own
// PipeWire and WirePlumber. Two playback streams are this tool's own clients:
// a radio (role Music, a 440 Hz tone) and a navigation prompt (role Navigation,
// 880 Hz). WirePlumber links them as it would any application. A capture
// stream on the default sink's monitor measures each tone's level separately
// (Goertzel), every 50 ms.
//
// Timeline (seconds from the radio's grant):
//   0  radio plays, client's own channelVolumes 1.0       -> reference level
//   1  the radio client sets its own channelVolumes 0.5    -> level x 0.5
//   2  pw-dump "before"; the prompt asks (GAIN_TRANSIENT_MAY_DUCK)
//      AUD ducks the radio (Props.volume 0.25), then unmutes the prompt
//   3  pw-dump "during"; the prompt releases; AUD restores the radio
//   4  pw-dump "after"; end
// If AUD's Props.volume multiplies with the client's channelVolumes, the radio
// is at 0.5 x 0.25 = 0.125 of the reference while ducked; if either overwrote
// the other it would be at 0.25 or 0.5.
//
// A second connection watches every Props change on the stream nodes and the
// sink. Every one must be one of AUD's own commands: anything else is a second
// writer, and is listed. It also watches AGL's role loopbacks, which the sound
// passes through and AUD never writes: one that is not at volume 1.0 and
// unmuted, at any time in the run, is a second writer too. Having seen none fails
// the check, unless --no-role-loopbacks says that the graph has none.
//
// Output (in --out DIR): levels.csv, events.txt, before/during/after.json
// (pw-dump), summary.txt. DIR must exist. Exit 0 when every check passes, 1 when
// one fails, 2 when the tool could not run (no PipeWire, DIR not writable).
//
// --hook-check: AUD does not run. One plain stream plays; exit 0 if it is muted
// within a second (the image's WirePlumber hook mutes every new stream).
//
// --master: after all that, the radio alone, AUD mutes the master for a second and
// unmutes it for a second (events "master muted", "master unmuted", "master done").
// One more check: both read back, on a sound device's sink softMute with them. The
// level is NOT checked here: the monitor is taken before the sink's volume. The
// sound card must be heard to be at the level it had before (the rig's recording).
//
// --own-client: what AUD's writes are worth when the stream's own client works
// against them (IVX-AUD 19.5, item 1). Three cases, each measured on the
// monitor. It reports HELD or BYPASSED per case and judges neither: exit 0 when
// all three were measured, 1 when one could not be.

#include "GraphCheck.h"
#include "PipeWire.h"
#include "Policy.h"
#include "Random.h"

#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>
#include <spa/param/props.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

using namespace ivx::audio;
using namespace ivx::audio::check;

namespace {

double seconds() {
    static const auto t0 = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

std::string outDir = ".";
std::ofstream events;

void event(const std::string& line) {
    char t[32];
    std::snprintf(t, sizeof t, "%9.3f ", seconds());
    events << t << line << "\n";
    events.flush();
    std::printf("%s%s\n", t, line.c_str());
}

// --- a playing client -----------------------------------------------------------

struct Tone {
    pw_thread_loop* loop = nullptr;
    pw_stream* stream = nullptr;
    spa_hook listener{};
    double hz = 0, phase = 0;

    Tone(const char* app, const char* role, const std::string& token, double frequency) : hz(frequency) {
        loop = pw_thread_loop_new(app, nullptr);
        pw_thread_loop_start(loop);
        pw_thread_loop_lock(loop);
        pw_properties* props = pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Playback",
                                                 PW_KEY_MEDIA_ROLE, role, PW_KEY_APP_NAME, app,
                                                 PW_KEY_NODE_NAME, app, "ivx.aud.stream", token.c_str(), nullptr);
        static const pw_stream_events ev = [] {
            pw_stream_events e{};
            e.version = PW_VERSION_STREAM_EVENTS;
            e.process = [](void* data) { static_cast<Tone*>(data)->fill(); };
            return e;
        }();
        stream = pw_stream_new_simple(pw_thread_loop_get_loop(loop), app, props, &ev, this);
        uint8_t buffer[1024];
        spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof buffer);
        spa_audio_info_raw info{};
        info.format = SPA_AUDIO_FORMAT_F32;
        info.channels = 2;
        info.rate = Rate;
        info.position[0] = SPA_AUDIO_CHANNEL_FL;
        info.position[1] = SPA_AUDIO_CHANNEL_FR;
        const spa_pod* params[1] = {spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &info)};
        pw_stream_connect(stream, PW_DIRECTION_OUTPUT, PW_ID_ANY,
                          pw_stream_flags(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS | PW_STREAM_FLAG_RT_PROCESS),
                          params, 1);
        pw_thread_loop_unlock(loop);
    }
    ~Tone() {
        pw_thread_loop_lock(loop);
        pw_stream_destroy(stream);
        pw_thread_loop_unlock(loop);
        pw_thread_loop_stop(loop);
        pw_thread_loop_destroy(loop);
    }
    void fill() {
        pw_buffer* b = pw_stream_dequeue_buffer(stream);
        if (!b) return;
        spa_data& d = b->buffer->datas[0];
        if (!d.data) return;
        const uint32_t stride = 2 * sizeof(float);
        uint32_t frames = d.maxsize / stride;
        if (b->requested && b->requested < frames) frames = uint32_t(b->requested);
        auto* out = static_cast<float*>(d.data);
        for (uint32_t i = 0; i < frames; ++i) {
            const float v = float(Amplitude * std::sin(phase));
            phase += 2 * M_PI * hz / Rate;
            if (phase > 2 * M_PI) phase -= 2 * M_PI;
            out[2 * i] = out[2 * i + 1] = v;
        }
        d.chunk->offset = 0;
        d.chunk->stride = stride;
        d.chunk->size = frames * stride;
        pw_stream_queue_buffer(stream, b);
    }
    // The client writes the very properties AUD writes: Props.volume, Props.mute.
    void overwrite(uint32_t property, float value) {
        pw_thread_loop_lock(loop);
        uint8_t buffer[256];
        spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof buffer);
        spa_pod_frame f;
        spa_pod_builder_push_object(&b, &f, SPA_TYPE_OBJECT_Props, SPA_PARAM_Props);
        spa_pod_builder_prop(&b, property, 0);
        if (property == SPA_PROP_mute) spa_pod_builder_bool(&b, value > 0.5f);
        else spa_pod_builder_float(&b, value);
        pw_stream_set_param(stream, SPA_PARAM_Props, static_cast<spa_pod*>(spa_pod_builder_pop(&b, &f)));
        pw_thread_loop_unlock(loop);
    }
    // The client's own volume (Props.channelVolumes), as an application's slider would set it.
    void ownVolume(float v) {
        pw_thread_loop_lock(loop);
        float values[2] = {v, v};
        pw_stream_set_control(stream, SPA_PROP_channelVolumes, 2, values, 0);
        pw_thread_loop_unlock(loop);
    }
};

// --- the meter on the sink's monitor --------------------------------------------

struct Meter {
    struct Sample { double t, radio, prompt; };
    pw_thread_loop* loop = nullptr;
    pw_stream* stream = nullptr;
    std::mutex m;
    std::vector<Sample> samples;
    std::vector<float> block;  // left channel, BlockFrames

    Meter() {
        loop = pw_thread_loop_new("aud-meter", nullptr);
        pw_thread_loop_start(loop);
        pw_thread_loop_lock(loop);
        pw_properties* props = pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Capture",
                                                 PW_KEY_MEDIA_ROLE, "Monitor", PW_KEY_STREAM_CAPTURE_SINK, "true",
                                                 PW_KEY_NODE_NAME, "aud-graph-check.meter", nullptr);
        static const pw_stream_events ev = [] {
            pw_stream_events e{};
            e.version = PW_VERSION_STREAM_EVENTS;
            e.process = [](void* data) { static_cast<Meter*>(data)->take(); };
            return e;
        }();
        stream = pw_stream_new_simple(pw_thread_loop_get_loop(loop), "aud-meter", props, &ev, this);
        uint8_t buffer[1024];
        spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof buffer);
        spa_audio_info_raw info{};
        info.format = SPA_AUDIO_FORMAT_F32;
        info.channels = 2;
        info.rate = Rate;
        info.position[0] = SPA_AUDIO_CHANNEL_FL;
        info.position[1] = SPA_AUDIO_CHANNEL_FR;
        const spa_pod* params[1] = {spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &info)};
        pw_stream_connect(stream, PW_DIRECTION_INPUT, PW_ID_ANY,
                          pw_stream_flags(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS | PW_STREAM_FLAG_RT_PROCESS),
                          params, 1);
        pw_thread_loop_unlock(loop);
    }
    ~Meter() {
        pw_thread_loop_lock(loop);
        pw_stream_destroy(stream);
        pw_thread_loop_unlock(loop);
        pw_thread_loop_stop(loop);
        pw_thread_loop_destroy(loop);
    }
    void take() {
        pw_buffer* b = pw_stream_dequeue_buffer(stream);
        if (!b) return;
        const spa_data& d = b->buffer->datas[0];
        if (d.data && d.chunk->size) {
            const auto* in = reinterpret_cast<const float*>(static_cast<const uint8_t*>(d.data) + d.chunk->offset);
            const uint32_t frames = d.chunk->size / (2 * sizeof(float));
            for (uint32_t i = 0; i < frames; ++i) {
                block.push_back(in[2 * i]);
                if (block.size() == BlockFrames) {
                    const Sample s{seconds(), level(block, RadioHz), level(block, PromptHz)};
                    block.clear();
                    std::lock_guard<std::mutex> lock(m);
                    samples.push_back(s);
                }
            }
        }
        pw_stream_queue_buffer(stream, b);
    }
    // Mean levels over [from, to).
    std::pair<double, double> mean(double from, double to) {
        std::lock_guard<std::mutex> lock(m);
        double r = 0, p = 0;
        int n = 0;
        for (const auto& s : samples)
            if (s.t >= from && s.t < to) {
                r += s.radio;
                p += s.prompt;
                ++n;
            }
        return n ? std::make_pair(r / n, p / n) : std::make_pair(-1.0, -1.0);
    }
};

// --- AUD's commands, and everything a watcher sees --------------------------------

struct Commands : Backend {
    Backend& inner;
    Writers* writers = nullptr;
    explicit Commands(Backend& b) : inner(b) {}
    void apply(const Command& c) override {
        if (writers) writers->command(c.node, c.property, c.value);
        char line[160];
        std::snprintf(line, sizeof line, "aud.command req=%llu node=%llu %s=%.4f", (unsigned long long)c.request,
                      (unsigned long long)c.node, name(c.property), c.value);
        event(line);
        inner.apply(c);
    }
};

struct Watcher : BackendEvents {
    std::vector<std::pair<double, PropertyValue>> changes;
    std::vector<StreamInfo> streams;
    Writers* writers = nullptr;
    void applied(uint64_t, uint64_t, double) override {}
    void failed(uint64_t, uint64_t, const std::string&) override {}
    void observed(uint64_t, const PropertyValue& v) override {
        changes.push_back({seconds(), v});
        if (writers) writers->change(changes.back().first, v.node, v.property, v.value);
        char line[160];
        std::snprintf(line, sizeof line, "graph.change node=%llu %s=%.4f", (unsigned long long)v.node, name(v.property), v.value);
        event(line);
    }
    void appeared(uint64_t, const StreamInfo& s) override { streams.push_back(s); }
    void gone(uint64_t, uint64_t) override {}
    void running(uint64_t, uint64_t, bool) override {}
    void restarted(uint64_t, const BackendSnapshot& s) override { streams = s.streams; }
};

struct Steady : Clock {
    Millis now() const override { return Millis(seconds() * 1000) + 1000; }
};

void dump(const std::string& phase) {
    const std::string cmd = "pw-dump > " + outDir + "/" + phase + ".json 2>/dev/null";
    event("dump " + phase + (std::system(cmd.c_str()) == 0 ? "" : " (pw-dump failed)"));
}

// One case of --own-client, on a graph connection, policy and streams of its own.
// Returns whether it could be measured.
bool ownClient(int number, std::ofstream& summary) {
    static const char* const what[] = {"", "ducked, raises its own channelVolumes to 4.0",
                                       "no focus, writes its mute back to false every 100 ms",
                                       "ducked, writes its Props.volume back to 1.0 every 100 ms"};
    Steady clock;
    RandomEntropy entropy;
    PipeWireBackend graph;
    Commands commands(graph);
    Policy aud(Config::reference(), commands, clock, entropy, (entropy.next() >> 12) | 1);
    graph.attach(aud);
    if (!graph.start()) return false;
    auto drive = [&](const std::function<bool()>& done, double s, const std::function<void()>& client = {}) {
        const double until = seconds() + s;
        double next = 0;
        while (seconds() < until) {
            if (client && seconds() >= next) {
                client();
                next = seconds() + 0.1;
            }
            graph.pump();
            aud.tick();
            if (done && done()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return done ? done() : true;
    };
    if (!drive([&] { return graph.connected(); }, 5)) return false;
    event("case " + std::to_string(number) + ": " + what[number]);
    const uint64_t pid = uint64_t(getpid());
    const ClientId radioApp{pid, "radio"}, navApp{pid, "navigation"};
    const Registered radioReg = aud.registerStream(radioApp, "radio"), navReg = aud.registerStream(navApp, "navigation");
    Meter meter;
    Tone radio("aud-check-radio", "Music", radioReg.token, RadioHz);
    Tone nav("aud-check-navigation", "Navigation", navReg.token, PromptHz);
    const Response playing = aud.request(radioApp, radioReg.stream, radioReg.token, aud.epoch(), FocusMode::Gain);
    auto bound = [&] {
        size_t n = 0;
        for (const auto& s : aud.snapshot().streams) n += s.node != 0;
        return n == 2 && aud.state(playing.lease) == LeaseState::Active;
    };
    if (!drive(bound, 5)) return false;
    drive(nullptr, 1.0);
    const double reference = meter.mean(seconds() - 0.6, seconds()).first;
    if (number == 2) {
        aud.release(radioApp, playing.lease, playing.token, aud.epoch());
    } else {
        const Response prompt = aud.request(navApp, navReg.stream, navReg.token, aud.epoch(), FocusMode::GainTransientMayDuck, 10000);
        if (!drive([&] { return aud.state(prompt.lease) == LeaseState::Active; }, 3)) return false;
    }
    drive(nullptr, 0.8);
    const double enforced = meter.mean(seconds() - 0.4, seconds()).first;
    event("the client starts");
    std::function<void()> client;
    if (number == 1) radio.ownVolume(4.0f);
    if (number == 2) client = [&] { radio.overwrite(SPA_PROP_mute, 0); };
    if (number == 3) client = [&] { radio.overwrite(SPA_PROP_volume, 1); };
    drive(nullptr, 1.5, client);
    const double during = meter.mean(seconds() - 0.8, seconds()).first;
    event("the client stops");
    drive(nullptr, 1.0);
    const double after = meter.mean(seconds() - 0.5, seconds()).first;
    const Snapshot snap = aud.snapshot();
    const double expected = number == 2 ? 0 : 0.25;
    const bool measured = reference > 0.01 && std::fabs(enforced / reference - expected) < 0.02;
    const bool held = std::fabs(during / reference - expected) < 0.02 && std::fabs(after / reference - expected) < 0.02;
    char line[400];
    std::snprintf(line, sizeof line,
                  "%s case %d: %s\n  of the reference: enforced x%.3f, while the client writes x%.3f, 1 s after it stops x%.3f; "
                  "AUD reports degraded: %s\n",
                  !measured ? "NOT MEASURED" : held ? "HELD" : "BYPASSED", number, what[number], enforced / reference,
                  during / reference, after / reference, snap.degraded ? "yes" : "no");
    summary << line;
    std::printf("%s", line);
    return measured;
}

}  // namespace

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i)
        if (std::string(argv[i]) == "--out") {
            if (++i == argc) {
                std::fprintf(stderr, "aud-graph-check: --out needs a folder\n");
                return 2;
            }
            outDir = argv[i];
        }
    events.open(outDir + "/events.txt");
    if (!events) {
        std::fprintf(stderr, "aud-graph-check: --out %s: cannot write events.txt there (the folder must exist)\n", outDir.c_str());
        return 2;
    }
    pw_init(&argc, &argv);
    std::printf("aud-graph-check: PipeWire %s (library), output in %s\n", pw_get_library_version(), outDir.c_str());
    for (int i = 1; i < argc; ++i)
        if (std::string(argv[i]) == "--own-client") {
            std::ofstream summary(outDir + "/summary.txt");
            bool all = true;
            for (int number = 1; number <= 3; ++number) all = ownClient(number, summary) && all;
            return all ? 0 : 1;
        }
    bool hookCheck = false, noRoleLoopbacks = false, master = false;
    for (int i = 1; i < argc; ++i) master = master || std::string(argv[i]) == "--master";
    for (int i = 1; i < argc; ++i) noRoleLoopbacks = noRoleLoopbacks || std::string(argv[i]) == "--no-role-loopbacks";
    for (int i = 1; i < argc; ++i) hookCheck = hookCheck || std::string(argv[i]) == "--hook-check";
    if (hookCheck) {
        PipeWireBackend watch;
        watch.birthMute(0);
        Watcher watcher;
        watch.attach(watcher);
        if (!watch.start()) return 2;
        for (int i = 0; i < 500 && !watch.connected(); ++i) {
            watch.pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        Tone probe("aud-hook-probe", "Music", "", RadioHz);
        bool muted = false;
        uint64_t node = 0;
        for (int i = 0; i < 100 && !muted; ++i) {
            watch.pump();
            for (const auto& st : watcher.streams)
                if (st.app == "aud-hook-probe") {
                    node = st.node;
                    muted = muted || st.muted;
                }
            for (const auto& [t, v] : watcher.changes)
                muted = muted || (node && v.node == node && v.property == Property::StreamMute && v.value > 0.5);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        event(std::string("hook check: stream ") + std::to_string(node) + (muted ? " muted by the session manager (no AUD)" : " NOT muted"));
        return muted ? 0 : 1;
    }

    Steady clock;
    RandomEntropy entropy;
    PipeWireBackend graph, watch;
    watch.birthMute(0);  // it sees a stream as it is born, the policy only then
    Commands commands(graph);
    const Config config = Config::reference();
    Policy aud(config, commands, clock, entropy, (entropy.next() >> 12) | 1);
    Watcher watcher;
    graph.attach(aud);
    watch.attach(watcher);
    std::vector<std::string> unmarked;
    graph.onUnmarked([&](const StreamInfo& s) {
        if (s.app.rfind("aud-check-", 0) == 0) unmarked.push_back(s.app);
    });
    Writers writers;
    commands.writers = watcher.writers = &writers;
    RoleLoopbacks roles;
    watch.onPlumbing([&](const PlumbingNode& n) {
        const std::string line = roles.see(n);
        if (!line.empty()) event("role.loopback " + line);
    });
    if (!graph.start() || !watch.start()) {
        std::fprintf(stderr, "PipeWire: %s\n", graph.error().c_str());
        return 2;
    }
    auto drive = [&](const std::function<bool()>& done, double s) {
        const double until = seconds() + s;
        while (seconds() < until) {
            graph.pump();
            aud.tick();
            watch.pump();
            if (done && done()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return done ? done() : true;
    };
    if (!drive([&] { return graph.connected() && watch.connected(); }, 5)) {
        std::fprintf(stderr, "no PipeWire daemon: %s\n", graph.error().c_str());
        return 2;
    }

    const uint64_t pid = uint64_t(getpid());
    const ClientId radioApp{pid, "radio"}, navApp{pid, "navigation"};
    const Registered radioReg = aud.registerStream(radioApp, "radio");
    const Registered navReg = aud.registerStream(navApp, "navigation");
    Meter meter;
    Tone radio("aud-check-radio", "Music", radioReg.token, RadioHz);
    Tone nav("aud-check-navigation", "Navigation", navReg.token, PromptHz);
    auto nodeOf = [&](const std::string& app) -> uint64_t {
        for (const auto& s : watcher.streams)
            if (s.app == app) return s.node;
        return 0;
    };
    drive([&] {
        size_t bound = 0;
        for (const auto& s : aud.snapshot().streams) bound += s.node != 0;
        return bound == 2 && nodeOf("aud-check-radio") && nodeOf("aud-check-navigation");
    }, 5);
    const uint64_t radioNode = nodeOf("aud-check-radio"), navNode = nodeOf("aud-check-navigation");
    event("streams radio=" + std::to_string(radioNode) + " navigation=" + std::to_string(navNode));

    const Response playing = aud.request(radioApp, radioReg.stream, radioReg.token, aud.epoch(), FocusMode::Gain);
    const bool radioActive = drive([&] { return aud.state(playing.lease) == LeaseState::Active; }, 3);
    event(std::string("radio lease ") + name(aud.state(playing.lease)));
    const double t0 = seconds();
    drive(nullptr, 1.0);                                  // reference: own volume 1.0
    radio.ownVolume(0.5);
    event("radio client: own channelVolumes 0.5");
    drive(nullptr, 1.0);                                  // own volume 0.5
    dump("before");
    const Response prompt = aud.request(navApp, navReg.stream, navReg.token, aud.epoch(),
                                        FocusMode::GainTransientMayDuck, 5000);
    const double asked = seconds();
    const bool promptActive = drive([&] { return aud.state(prompt.lease) == LeaseState::Active; }, 3);
    const double granted = seconds();
    event(std::string("prompt lease ") + name(aud.state(prompt.lease)));
    drive(nullptr, 1.0);
    dump("during");
    const auto ownDuring = watch.channelVolumes(radioNode);  // the client's own volume, as the node reports it
    aud.release(navApp, prompt.lease, prompt.token, aud.epoch());
    const double released = seconds();
    event("prompt released");
    drive(nullptr, 1.0);
    dump("after");
    const double end = seconds();
    bool masterMuted = false, masterBack = false;
    if (master) {
        auto to = [&](bool mute) {
            return aud.setUserMute(aud.binding(), aud.epoch(), mute) == Reason::None &&
                   drive([&] { return aud.snapshot().userMute == mute && graph.masterSoftMute() == (mute && graph.masterIsDevice()); }, 2);
        };
        masterMuted = to(true);
        event("master muted");
        drive(nullptr, 1.0);
        masterBack = to(false);
        event("master unmuted");
        drive(nullptr, 1.0);
        event("master done");
    }

    // Levels, settled: skip 300 ms after each change.
    const auto reference = meter.mean(t0 + 0.3, t0 + 1.0);
    const auto own = meter.mean(t0 + 1.3, asked);
    const auto ducked = meter.mean(granted + 0.3, released);
    const auto restored = meter.mean(released + 0.3, end);
    {
        std::ofstream csv(outDir + "/levels.csv");
        csv << "t,radio_440Hz,prompt_880Hz\n";
        std::lock_guard<std::mutex> lock(meter.m);
        for (const auto& s : meter.samples) csv << s.t << "," << s.radio << "," << s.prompt << "\n";
    }

    // Who wrote what: every change on the two streams and the master must be AUD's,
    // and nobody may have touched a role loopback.
    std::vector<std::string> others = roles.problems(noRoleLoopbacks);
    const std::set<uint64_t> judged{radioNode, navNode, MasterNode};
    for (const auto& line : writers.others(judged)) others.push_back(line);

    const double r = reference.first;
    const double ownRatio = own.first / r, duckRatio = ducked.first / r, restoreRatio = restored.first / r;
    const double duckGain = config.trim("media") * 0.25;
    struct Check { const char* name; bool pass; };
    std::vector<Check> checks = {
        {"radio granted by AUD", radioActive},
        {"prompt granted by AUD", promptActive},
        {"radio audible at the reference", r > 0.01},
        {"client's own volume halves it (x0.5)", std::fabs(ownRatio - 0.5) < 0.05},
        {"ducked: own volume x AUD's 0.25 multiply (x0.125)", std::fabs(duckRatio - 0.5 * duckGain) < 0.02},
        {"prompt audible while granted", ducked.second > 0.25 * Amplitude},
        {"restored to the client's own level (x0.5)", std::fabs(restoreRatio - 0.5) < 0.05},
        {"prompt silent after release", restored.second < 0.01},
        {"no second writer on the streams, the role loopbacks or the master", others.empty()},
    };
    if (master) checks.push_back({"master muted and unmuted, read back (its level: on the sound card)", masterMuted && masterBack});
    std::ofstream summary(outDir + "/summary.txt");
    char line[1024];
    std::snprintf(line, sizeof line,
                  "PipeWire library %s\nlevels (peak amplitude at 440 Hz / 880 Hz on the sink monitor):\n"
                  "  reference   %.4f / %.4f\n  own 0.5     %.4f / %.4f  (x%.3f)\n"
                  "  ducked      %.4f / %.4f  (x%.3f)\n  restored    %.4f / %.4f  (x%.3f)\n"
                  "grant %.0f ms after the request\n",
                  pw_get_library_version(), reference.first, reference.second, own.first, own.second, ownRatio,
                  ducked.first, ducked.second, duckRatio, restored.first, restored.second, restoreRatio,
                  (granted - asked) * 1000);
    summary << line;
    summary << "master (MasterGain/MasterMute): " << graph.masterName() << "\n";
    summary << "role loopbacks watched: " << roles.seen() << "\n";
    summary << "radio node while ducked: Props.volume 0.25 by AUD, channelVolumes [";
    for (size_t i = 0; i < ownDuring.size(); ++i) summary << (i ? " " : "") << ownDuring[i];
    summary << "] by the client\n";
    for (const auto& h : writers.hook(judged)) summary << "  the hook's mute, before AUD's first write: " << h << "\n";
    for (const auto& u : unmarked) summary << "  not marked by the hook after 1 s: " << u << "\n";
    for (const auto& o : others) summary << "  other writer: " << o << "\n";
    bool all = true;
    for (const auto& c : checks) {
        summary << (c.pass ? "PASS " : "FAIL ") << c.name << "\n";
        all = all && c.pass;
    }
    summary.close();
    if (!summary) {
        std::fprintf(stderr, "aud-graph-check: --out %s: cannot write summary.txt\n", outDir.c_str());
        return 2;
    }
    std::ifstream again(outDir + "/summary.txt");
    std::printf("%s", std::string(std::istreambuf_iterator<char>(again), {}).c_str());
    return all ? 0 : 1;
}
