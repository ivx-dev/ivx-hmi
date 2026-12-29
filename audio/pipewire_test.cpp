// AUD's PipeWire backend against a private PipeWire daemon (host tier): a null
// sink, test streams made by this process as PipeWire clients, and a second
// writer. No session manager, so nothing is linked, and a stream runs only where
// the test asks for it (node.always-process); the measured duck on a real graph is step 4's target evidence, not this test's.
//
// The wrapper (run-pipewire.sh) sets the environment both sides need and names
// the daemon (PW_BIN), its library path (PW_LIBS) and config (PW_CONF). The
// daemon runs under this binary's own dynamic loader, the toolchain's.

#include "PipeWire.h"
#include "Policy.h"
#include "Random.h"

#include <pipewire/extensions/metadata.h>
#include <pipewire/impl.h>
#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>
#include <spa/param/props.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <map>
#include <memory>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <sstream>
#include <string>
#include <sys/wait.h>
#include <atomic>
#include <thread>
#include <unistd.h>
#include <vector>

using namespace ivx::audio;

#define CHECK(c)                                                    \
    do {                                                            \
        if (!(c)) {                                                 \
            std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); \
            std::exit(1);                                           \
        }                                                           \
    } while (0)

namespace {

// --- the daemon -------------------------------------------------------------

pid_t daemonPid = 0;

std::string loader() {  // this process's dynamic loader
    std::ifstream maps("/proc/self/maps");
    for (std::string line; std::getline(maps, line);) {
        const auto at = line.find('/');
        if (at != std::string::npos && line.find("ld-linux") != std::string::npos) return line.substr(at);
    }
    return {};
}

void startDaemon() {
    std::vector<std::string> args{loader(), "--library-path", std::getenv("PW_LIBS"), std::getenv("PW_BIN"),
                                  "-c", std::getenv("PW_CONF")};
    daemonPid = fork();
    if (daemonPid == 0) {
        std::vector<char*> argv;
        for (auto& a : args) argv.push_back(a.data());
        argv.push_back(nullptr);
        execv(argv[0], argv.data());
        _exit(127);
    }
}

void stopDaemon() {
    if (!daemonPid) return;
    kill(daemonPid, SIGTERM);
    waitpid(daemonPid, nullptr, 0);
    daemonPid = 0;
}

// --- what the backend reported ------------------------------------------------

struct Recorder : BackendEvents {
    struct Applied { uint64_t epoch, request; double value; };
    std::vector<Applied> applies;
    std::vector<std::pair<uint64_t, std::string>> failures;  // request, why
    std::vector<PropertyValue> observations;
    std::vector<StreamInfo> appearances;
    std::vector<uint64_t> departures;
    std::vector<std::pair<uint64_t, BackendSnapshot>> restarts;

    void applied(uint64_t epoch, uint64_t request, double value) override { applies.push_back({epoch, request, value}); }
    void failed(uint64_t, uint64_t request, const std::string& why) override { failures.push_back({request, why}); }
    void observed(uint64_t, const PropertyValue& v) override { observations.push_back(v); }
    void appeared(uint64_t, const StreamInfo& s) override { appearances.push_back(s); }
    void gone(uint64_t, uint64_t node) override { departures.push_back(node); }
    std::map<uint64_t, bool> runs;
    std::map<uint64_t, double> own;
    void ownVolume(uint64_t, uint64_t node, double v) override { own[node] = v; }
    void running(uint64_t, uint64_t node, bool on) override { runs[node] = on; }
    void restarted(uint64_t epoch, const BackendSnapshot& s) override { restarts.push_back({epoch, s}); }

    double mute(uint64_t node) const {  // the last one reported
        double v = -1;
        for (const auto& s : appearances)
            if (s.node == node) v = s.muted;
        for (const auto& o : observations)
            if (o.node == node && o.property == Property::StreamMute) v = o.value;
        return v;
    }
    const Applied* applyOf(uint64_t request) const {
        for (const auto& a : applies)
            if (a.request == request) return &a;
        return nullptr;
    }
    const StreamInfo* stream(const std::string& token) const {
        for (const auto& s : appearances)
            if (s.token == token) return &s;
        return nullptr;
    }
};

bool waitFor(PipeWireBackend& b, const std::function<bool()>& done, int ms = 3000) {
    for (int t = 0; t < ms; t += 10) {
        b.pump();
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    b.pump();
    return done();
}

// The daemon's start is no measurement: only its end, or a limit below the minute this test has, stops the wait for it.
// What it says is in this test's log.
bool daemonUp(PipeWireBackend& b, const std::function<bool()>& done) {
    const auto ended = [] {
        siginfo_t how{};
        return waitid(P_PID, id_t(daemonPid), &how, WEXITED | WNOHANG | WNOWAIT) != 0 || how.si_pid == daemonPid;
    };
    if (waitFor(b, [&] { return done() || ended(); }, 40000) && done()) return true;
    std::fprintf(stderr, "no PipeWire daemon: %s\n", ended() ? "it has ended" : "not up after 40 s, still running");
    return false;
}

double valueIn(const BackendSnapshot& s, Property p) {
    for (const auto& v : s.values)
        if (v.node == MasterNode && v.property == p) return v.value;
    return -1;
}

// --- a test client: one playback stream -------------------------------------

struct Client {
    pw_thread_loop* loop = nullptr;
    pw_stream* stream = nullptr;

    Client(const char* app, const char* role, const char* token, const char* claimedPid = nullptr,
           const char* linkGroup = nullptr, bool runs = false) {
        loop = pw_thread_loop_new("test-client", nullptr);
        pw_thread_loop_start(loop);
        pw_thread_loop_lock(loop);
        pw_properties* props = pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Playback",
                                                 PW_KEY_MEDIA_ROLE, role, PW_KEY_APP_NAME, app, nullptr);
        if (token) pw_properties_set(props, "ivx.aud.stream", token);
        if (claimedPid) {  // it says it is another process, of root
            pw_properties_set(props, PW_KEY_APP_PROCESS_ID, claimedPid);
            pw_properties_set(props, PW_KEY_SEC_PID, claimedPid);
            pw_properties_set(props, PW_KEY_SEC_UID, "0");
        }
        if (linkGroup) pw_properties_set(props, PW_KEY_NODE_LINK_GROUP, linkGroup);
        if (runs) {  // what a session manager would do: ports, and a reason to run
            pw_properties_set(props, "adapter.auto-port-config", "{ mode = dsp }");
            pw_properties_set(props, PW_KEY_NODE_ALWAYS_PROCESS, "true");
        }
        static const pw_stream_events events = [] {
            pw_stream_events e{};
            e.version = PW_VERSION_STREAM_EVENTS;
            return e;
        }();
        stream = pw_stream_new_simple(pw_thread_loop_get_loop(loop), app, props, &events, this);
        uint8_t buffer[1024];
        spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof buffer);
        spa_audio_info_raw info{};
        info.format = SPA_AUDIO_FORMAT_F32;
        info.channels = 2;
        info.rate = 48000;
        info.position[0] = SPA_AUDIO_CHANNEL_FL;
        info.position[1] = SPA_AUDIO_CHANNEL_FR;
        const spa_pod* params[1] = {spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &info)};
        pw_stream_connect(stream, PW_DIRECTION_OUTPUT, PW_ID_ANY, PW_STREAM_FLAG_MAP_BUFFERS, params, 1);
        pw_thread_loop_unlock(loop);
    }
    ~Client() {
        pw_thread_loop_lock(loop);
        pw_stream_destroy(stream);
        pw_thread_loop_unlock(loop);
        pw_thread_loop_stop(loop);
        pw_thread_loop_destroy(loop);
    }
    uint32_t id() {  // the node's, which the daemon gives anew when the node is gone
        pw_thread_loop_lock(loop);
        const uint32_t v = pw_stream_get_node_id(stream);
        pw_thread_loop_unlock(loop);
        return v;
    }
    // The node's scalar volume and mute, as a session manager's role policy writes
    // them (pw_stream_set_control would send the volume as an array, which is ignored).
    void nodeVolume(float volume, bool muted) {
        pw_thread_loop_lock(loop);
        uint8_t buffer[256];
        spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof buffer);
        spa_pod_frame f;
        spa_pod_builder_push_object(&b, &f, SPA_TYPE_OBJECT_Props, SPA_PARAM_Props);
        spa_pod_builder_prop(&b, SPA_PROP_volume, 0);
        spa_pod_builder_float(&b, volume);
        spa_pod_builder_prop(&b, SPA_PROP_mute, 0);
        spa_pod_builder_bool(&b, muted);
        pw_stream_set_param(stream, SPA_PARAM_Props, static_cast<spa_pod*>(spa_pod_builder_pop(&b, &f)));
        pw_thread_loop_unlock(loop);
    }
    // The client's own volume: Props.channelVolumes, which AUD never writes.
    void ownVolume(float v) {
        pw_thread_loop_lock(loop);
        float values[2] = {v, v};
        pw_stream_set_control(stream, SPA_PROP_channelVolumes, 2, values, 0);
        pw_thread_loop_unlock(loop);
    }
};

// --- a call's microphone: a capture stream, or the canceller's source, whose Props mute is watched --------------

struct Mic {
    pw_thread_loop* loop = nullptr;
    pw_stream* stream = nullptr;
    std::atomic<int> mute{-1};  // -1: never told

    // name: node.name; role: media.role; mediaClass: none, a capture stream; else e.g. Audio/Source/Internal (as a source).
    Mic(const char* name, const char* role, const char* mediaClass = nullptr) {
        loop = pw_thread_loop_new("test-mic", nullptr);
        pw_thread_loop_start(loop);
        pw_thread_loop_lock(loop);
        pw_properties* props = pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, mediaClass ? "Playback" : "Capture",
                                                 PW_KEY_MEDIA_ROLE, role, PW_KEY_NODE_NAME, name, nullptr);
        if (mediaClass) pw_properties_set(props, PW_KEY_MEDIA_CLASS, mediaClass);
        static const pw_stream_events events = [] {
            pw_stream_events e{};
            e.version = PW_VERSION_STREAM_EVENTS;
            e.param_changed = [](void* data, uint32_t id, const spa_pod* param) {
                if (id != SPA_PARAM_Props || !param || !spa_pod_is_object(param)) return;
                const auto* obj = reinterpret_cast<const spa_pod_object*>(param);
                const spa_pod_prop* prop;
                SPA_POD_OBJECT_FOREACH(obj, prop) {
                    bool b;
                    if (prop->key == SPA_PROP_mute && spa_pod_get_bool(&prop->value, &b) == 0) static_cast<Mic*>(data)->mute = b;
                }
            };
            return e;
        }();
        stream = pw_stream_new_simple(pw_thread_loop_get_loop(loop), name, props, &events, this);
        uint8_t buffer[1024];
        spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof buffer);
        spa_audio_info_raw info{};
        info.format = SPA_AUDIO_FORMAT_F32;
        info.channels = 1;
        info.rate = 48000;
        info.position[0] = SPA_AUDIO_CHANNEL_MONO;
        const spa_pod* params[1] = {spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &info)};
        pw_stream_connect(stream, mediaClass ? PW_DIRECTION_OUTPUT : PW_DIRECTION_INPUT, PW_ID_ANY, PW_STREAM_FLAG_MAP_BUFFERS, params, 1);
        pw_thread_loop_unlock(loop);
    }
    uint32_t id() {
        pw_thread_loop_lock(loop);
        const uint32_t v = pw_stream_get_node_id(stream);
        pw_thread_loop_unlock(loop);
        return v;
    }
    uint64_t serial() {  // 0 until the daemon has said it
        pw_thread_loop_lock(loop);
        const pw_properties* p = pw_stream_get_properties(stream);
        const char* v = p ? pw_properties_get(p, PW_KEY_OBJECT_SERIAL) : nullptr;
        const uint64_t out = v ? std::strtoull(v, nullptr, 10) : 0;
        pw_thread_loop_unlock(loop);
        return out;
    }
    ~Mic() {
        pw_thread_loop_lock(loop);
        pw_stream_destroy(stream);
        pw_thread_loop_unlock(loop);
        pw_thread_loop_stop(loop);
        pw_thread_loop_destroy(loop);
    }
};

// The session manager's hook as meta-ivx has it: a mute, then the mark, in a metadata
// object this side implements and exports, as WirePlumber's ImplMetadata does.
struct Hook {
    pw_thread_loop* loop = pw_thread_loop_new("test-hook", nullptr);
    pw_context* context = nullptr;
    pw_core* core = nullptr;
    pw_impl_metadata* marks = nullptr;
    pw_proxy* exported = nullptr;
    Hook() {
        context = pw_context_new(pw_thread_loop_get_loop(loop), nullptr, 0);
        CHECK(context);
        pw_context_load_module(context, "libpipewire-module-metadata", nullptr, nullptr);  // makes metadata exportable
        pw_thread_loop_start(loop);
        pw_thread_loop_lock(loop);
        core = pw_context_connect(context, nullptr, 0);
        CHECK(core);
        marks = pw_context_create_metadata(context, "ivx-aud", nullptr, 0);
        CHECK(marks);
        pw_impl_metadata_register(marks, nullptr);
        const spa_dict_item name[] = {{PW_KEY_METADATA_NAME, "ivx-aud"}};  // the global carries only what is given here
        const spa_dict called{0, 1, name};
        exported = pw_core_export(core, PW_TYPE_INTERFACE_Metadata, &called, pw_impl_metadata_get_implementation(marks), 0);
        CHECK(exported);
        pw_thread_loop_unlock(loop);
    }
    // The subject is the node's id: the daemon passes on only what is about an object the
    // reader may see. The value is its serial.
    void mark(Client& client, uint64_t serial, const char* key = "muted") { mark(client.id(), serial, key); }
    void mark(uint32_t id, uint64_t serial, const char* key = "muted") {
        pw_thread_loop_lock(loop);
        pw_impl_metadata_set_property(marks, id, key, "Spa:String", std::to_string(serial).c_str());
        pw_thread_loop_unlock(loop);
    }
    ~Hook() {
        pw_thread_loop_stop(loop);
        pw_proxy_destroy(exported);
        pw_core_disconnect(core);
        pw_impl_metadata_destroy(marks);
        pw_context_destroy(context);
        pw_thread_loop_destroy(loop);
    }
};

}  // namespace

int main() {
    pw_init(nullptr, nullptr);
    Recorder rec;
    PipeWireBackend pw;
    pw.attach(rec);
    pw.birthMute(0);  // no session manager here; PW-12 plays its hook
    std::vector<PlumbingNode> plumbing;
    pw.onPlumbing([&](const PlumbingNode& n) { plumbing.push_back(n); });
    uint64_t request = 0;
    auto command = [&](uint64_t node, Property p, double v) {
        pw.apply({pw.epoch(), ++request, node, p, v});
        return request;
    };

    {   // No daemon yet: not an error to start, nothing announced, it keeps trying.
        CHECK(pw.start());
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        CHECK(pw.pump() == 0 && !pw.connected() && pw.epoch() == 0 && !pw.error().empty());
        CHECK(pw.present() == CallMute::Presence::Unknown);  // no graph known: a kept mute is not ended for it
        startDaemon();
        CHECK(daemonUp(pw, [&] { return rec.restarts.size() == 1; }));
        const auto& [epoch, snap] = rec.restarts[0];
        CHECK(epoch == 1 && pw.connected() && snap.streams.empty());
        CHECK(valueIn(snap, Property::MasterGain) == 1.0 && valueIn(snap, Property::MasterMute) == 0.0);
        CHECK(pw.masterName() == "ivx-null");  // not the higher-priority plumbing sink
        std::printf("PASS PW-01 connects when the daemon comes; restarted(epoch 1) with the graph: null sink as master, not the plumbing sink\n");
    }

    {   // A call's route with no phone's Bluetooth card in the graph: none to set, nothing written (the switch itself: M6).
        CHECK(pw.route(true) == CallCard::Outcome::NoCard && pw.route(false) == CallCard::Outcome::NoCard);
        std::printf("PASS PW-14 a call's route without a Bluetooth card: none\n");
    }

    {   // A call's microphone is born muted: the session manager's hook mutes it and marks it (ivx-aud, key muted, its
        // serial). The backend touches only marked call nodes, each to the state wanted (muted until told otherwise), and
        // sets it again on a new mark (WirePlumber restarted). An unmarked one is left alone and said once.
        const auto is = [](Mic& m, int v) {
            for (int i = 0; i < 100 && m.mute != v; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(20));
            return m.mute == v;
        };
        const auto serialOf = [](Mic& m) {
            uint64_t s = 0;
            for (int i = 0; i < 100 && !(s = m.serial()); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(20));
            return s;
        };
        std::vector<std::string> unmarkedCalls;
        pw.onUnmarkedCall([&](const std::string& name) { unmarkedCalls.push_back(name); });
        CHECK(pw.present() == CallMute::Presence::None);
        auto hook = std::make_unique<Hook>();
        auto phone = std::make_unique<Mic>("bluez_output.00_00_5E_00_53_01.1", "Communication");
        auto stray = std::make_unique<Mic>("bluez_output.00_00_5E_00_53_02.1", "Communication");
        auto aa = std::make_unique<Mic>("projection.mic", "Call");
        Mic nina("nina.recorder", "Communication");
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        CHECK(pw.present() == CallMute::Presence::Some);
        for (auto* m : {phone.get(), stray.get(), aa.get(), &nina}) m->mute = -1;  // each stream's own first Props: not a write
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        CHECK(phone->mute == -1 && aa->mute == -1);                 // not marked yet: left alone
        hook->mark(phone->id(), serialOf(*phone));
        hook->mark(aa->id(), serialOf(*aa));
        CHECK(is(*phone, 1) && is(*aa, 1));                         // marked: the state wanted, muted as born
        CHECK(pw.mute(false) == CallMute::Outcome::Done && is(*phone, 0) && is(*aa, 0));  // a Call turn granted
        CHECK(waitFor(pw, [&] { return !unmarkedCalls.empty(); }, 3000));
        CHECK(unmarkedCalls == std::vector<std::string>{"bluez_output.00_00_5E_00_53_02.1"});  // said once, only it
        CHECK(stray->mute == -1 && nina.mute == -1);                // never touched
        CHECK(pw.mute(true) == CallMute::Outcome::Done && is(*phone, 1) && is(*aa, 1) && stray->mute == -1);
        CHECK(pw.mute(false) == CallMute::Outcome::Done && is(*aa, 0));
        // WirePlumber restarts: its metadata goes and comes back; the new hook mutes and marks again what is there.
        hook.reset();
        hook = std::make_unique<Hook>();
        aa->mute = -1;
        hook->mark(aa->id(), serialOf(*aa));
        CHECK(is(*aa, 0));                                          // the state wanted, written again
        auto canceller = std::make_unique<Mic>("ivx.call.source", "", "Audio/Source/Internal");
        hook->mark(canceller->id(), serialOf(*canceller));
        CHECK(is(*canceller, 0));                                   // its new canceller, too
        CHECK(!waitFor(pw, [&] { return unmarkedCalls.size() > 1; }, 1500));  // the stray one said only once
        for (auto* m : {&canceller, &phone, &stray, &aa}) m->reset();
        bool none = false;
        for (int i = 0; i < 100 && !(none = pw.present() == CallMute::Presence::None); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(20));
        CHECK(none);  // her recorder is no call's microphone
        hook.reset();
        pw.onUnmarkedCall({});
        CHECK(pw.mute(true) == CallMute::Outcome::Done);  // as born, for what comes later
        std::printf("PASS PW-15 a call's microphone born muted: only marked call nodes are set, to the state wanted, again on a new mark; an unmarked one is said once; whether one is left\n");
    }

    uint64_t radioNode = 0;
    {   // A stream appears with its token and the pid PipeWire saw, not the one it claims.
        Client loopback("loopback-out", "Loopback", "tok-plumbing", nullptr, "test-loopback");
        Client radio("radio", "Music", "tok-radio", "1");
        CHECK(waitFor(pw, [&] { return rec.stream("tok-radio"); }));
        const StreamInfo s = *rec.stream("tok-radio");
        radioNode = s.node;
        CHECK(s.node > 0 && s.app == "radio" && s.mediaRole == "Music" && s.pid == uint64_t(getpid()));
        CHECK(getuid() != 0 && s.uid == getuid());  // whose it is, by the socket
        CHECK(s.gain == 1.0 && !s.muted);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        pw.pump();
        CHECK(!rec.stream("tok-plumbing"));  // a link-group stream is the graph's, not an application
        std::printf("PASS PW-02 stream appeared: serial %llu, token, role, pid from the socket (claimed 1); link-group stream ignored\n",
                    (unsigned long long)s.node);

        // Commands are confirmed from what the node reports back.
        const uint64_t duck = command(s.node, Property::StreamGain, 0.25);
        const uint64_t mute = command(s.node, Property::StreamMute, 1);
        CHECK(waitFor(pw, [&] { return rec.applyOf(duck) && rec.applyOf(mute); }));
        CHECK(std::fabs(rec.applyOf(duck)->value - 0.25) < 1e-4 && rec.applyOf(mute)->value == 1.0);
        const uint64_t again = command(s.node, Property::StreamMute, 1);  // already so
        CHECK(waitFor(pw, [&] { return rec.applyOf(again); }));
        const uint64_t unmute = command(s.node, Property::StreamMute, 0);
        CHECK(waitFor(pw, [&] { return rec.applyOf(unmute); }));
        std::printf("PASS PW-03 StreamGain 0.25 and StreamMute confirmed by the node's Props; a no-op confirmed at once\n");

        // The client's own volume is a different property: AUD's gain stays.
        radio.ownVolume(0.5);
        CHECK(waitFor(pw, [&] {
            const auto v = pw.channelVolumes(s.node);
            return v.size() == 2 && std::fabs(v[0] - 0.5) < 1e-4;
        }));
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        pw.pump();
        for (const auto& o : rec.observations) CHECK(!(o.node == s.node && o.property == Property::StreamGain));
        CHECK(rec.own[s.node] == 0.5);
        radio.ownVolume(4.0);
        CHECK(waitFor(pw, [&] { return rec.own[s.node] == 4.0; }));
        radio.ownVolume(0.5);
        CHECK(waitFor(pw, [&] { return rec.own[s.node] == 0.5; }));
        std::printf("PASS PW-04 the client's channelVolumes 0.5 leaves AUD's Props.volume 0.25 alone\n");

        {   // The graph's plumbing is watched, though AUD never takes it for a stream.
            auto saw = [&](const char* name, double volume, bool muted) {
                for (const auto& n : plumbing)
                    if (n.name == name && n.node && std::fabs(n.volume - volume) < 1e-4 && n.muted == muted) return true;
                return false;
            };
            // As first reported; and now that it is there for certain, still no application's stream.
            CHECK(waitFor(pw, [&] { return saw("loopback-like", 1.0, false) && saw("loopback-out", 1.0, false); }));
            CHECK(!rec.stream("tok-plumbing"));
            const size_t before = rec.observations.size();
            loopback.nodeVolume(0.2f, false);
            CHECK(waitFor(pw, [&] { return saw("loopback-out", 0.2, false); }));
            loopback.nodeVolume(0.2f, true);
            CHECK(waitFor(pw, [&] { return saw("loopback-out", 0.2, true); }));
            CHECK(rec.observations.size() == before);
            for (const auto& n : plumbing) CHECK(n.name != "radio" && n.name != "ivx-null");
            std::printf("PASS PW-11 plumbing nodes report their volume and mute, first and on change, and only to onPlumbing()\n");
        }

        {   // Another writer on the same daemon is observed, never confirmed.
            Recorder other;
            PipeWireBackend second;
            second.attach(other);
            second.birthMute(0);
            CHECK(second.start());
            CHECK(waitFor(second, [&] { return !other.restarts.empty(); }));
            // An independent reader sees AUD's writes on the node itself.
            bool onNode = false;
            for (const auto& t : other.restarts[0].second.streams)
                if (t.node == s.node) onNode = std::fabs(t.gain - 0.25) < 1e-4 && !t.muted;
            CHECK(onNode && std::fabs(valueIn(other.restarts[0].second, Property::MasterGain) - 1.0) < 1e-4);
            second.apply({second.epoch(), 900, s.node, Property::StreamGain, 0.7});
            second.apply({second.epoch(), 901, MasterNode, Property::MasterGain, 0.3});
            CHECK(waitFor(second, [&] { return other.applyOf(900) && other.applyOf(901); }));
            auto saw = [&](uint64_t node, Property p, double v) {
                for (const auto& o : rec.observations)
                    if (o.node == node && o.property == p && std::fabs(o.value - v) < 1e-4) return true;
                return false;
            };
            CHECK(waitFor(pw, [&] { return saw(s.node, Property::StreamGain, 0.7) && saw(MasterNode, Property::MasterGain, 0.3); }));
            std::printf("PASS PW-05 a second writer's stream gain 0.7 and master 0.3 reach AUD as observed()\n");
        }

        // The master: Props.volume on the default sink.
        const uint64_t base = command(MasterNode, Property::MasterGain, 0.65);
        const uint64_t quiet = command(MasterNode, Property::MasterMute, 1);
        CHECK(waitFor(pw, [&] { return rec.applyOf(base) && rec.applyOf(quiet); }));
        CHECK(std::fabs(rec.applyOf(base)->value - 0.65) < 1e-4);
        // This sink has a device.id: the mute must not end its use of softVolumes.
        CHECK(waitFor(pw, [&] { return pw.masterSoftMute(); }));
        const uint64_t loud = command(MasterNode, Property::MasterMute, 0);
        CHECK(waitFor(pw, [&] { return rec.applyOf(loud); }));
        CHECK(waitFor(pw, [&] { return !pw.masterSoftMute(); }));
        std::printf("PASS PW-06 MasterGain 0.65 and MasterMute confirmed on the null sink; a device's sink is muted with softMute too\n");

        // Wrong targets fail; an earlier epoch is dropped.
        const uint64_t bad = command(424242, Property::StreamGain, 0.5);
        const uint64_t crossed = command(MasterNode, Property::StreamGain, 0.5);
        CHECK(waitFor(pw, [&] { return rec.failures.size() == 2; }));
        CHECK(rec.failures[0].first == bad && rec.failures[1].first == crossed);
        const size_t stale = pw.stale();
        pw.apply({pw.epoch() - 1, ++request, s.node, Property::StreamGain, 0.1});
        CHECK(pw.stale() == stale + 1);
        std::printf("PASS PW-07 unknown node and master/stream mix-ups fail; a stale epoch is dropped\n");
    }
    CHECK(waitFor(pw, [&] { return rec.departures.size() == 1 && rec.departures[0] == radioNode; }));
    std::printf("PASS PW-08 the stream's end is gone(serial)\n");

    {   // AUD itself over the graph: the policy core drives a second connection;
        // the first one (rec) reads what reaches the nodes, as another writer.
        struct Steady : Clock {
            std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
            Millis now() const override {
                return Millis(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count()) + 1000;
            }
        } clock;
        RandomEntropy entropy;
        PipeWireBackend graph;
        std::vector<uint64_t> unmarked;
        graph.onUnmarked([&](const StreamInfo& s) { unmarked.push_back(s.node); });
        std::vector<bool> marksThere;
        graph.onMarks([&](bool there) { marksThere.push_back(there); });
        const Config config = Config::reference();
        Policy aud(config, graph, clock, entropy, 77);
        graph.attach(aud);
        Snapshot known;
        aud.connect({}, [&](const Snapshot& s) { known = s; });
        CHECK(graph.start());
        auto drive = [&](const std::function<bool()>& done, int ms = 3000) {
            for (int t = 0; t < ms; t += 5) {
                graph.pump();
                aud.tick();
                pw.pump();
                if (done()) return true;
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            return done();
        };
        CHECK(drive([&] { return graph.connected(); }));
        const ClientId radioApp{uint64_t(getpid()), "radio"}, navApp{uint64_t(getpid()), "navigation"};
        const Registered radioReg = aud.registerStream(radioApp, "radio");
        const Registered navReg = aud.registerStream(navApp, "navigation");
        CHECK(radioReg.reason == Reason::None && navReg.reason == Reason::None);
        // The prompt's node is the older one, so that no order of nodes helps, and the
        // radio runs: AUD does not wait for the duck of a stream that is silent.
        Client nav("navigation", "Navigation", navReg.token.c_str());
        CHECK(drive([&] { return rec.stream(navReg.token); }));
        Client radio("radio", "Music", radioReg.token.c_str(), nullptr, nullptr, true);
        CHECK(drive([&] { return rec.stream(radioReg.token); }));
        // This recorder has connections of its own: that it sees a stream, or its mute,
        // does not say that AUD does, nor the other way round.
        CHECK(drive([&] {
            size_t n = 0;
            for (const auto& s : known.streams)
                n += s.node && rec.mute(s.node) == 1.0;
            return n == 2;
        }));
        const uint64_t radioNode = rec.stream(radioReg.token)->node, navNode = rec.stream(navReg.token)->node;

        const Response playing = aud.request(radioApp, radioReg.stream, radioReg.token, aud.epoch(), FocusMode::Gain);
        CHECK(drive([&] { return aud.state(playing.lease) == LeaseState::Active; }));
        CHECK(navNode < radioNode && drive([&] { return rec.runs[radioNode] || rec.stream(radioReg.token)->running; }));
        const size_t from = rec.observations.size();
        const Response prompt = aud.request(navApp, navReg.stream, navReg.token, aud.epoch(),
                                            FocusMode::GainTransientMayDuck, 5000);
        CHECK(prompt.state == LeaseState::Pending);
        CHECK(drive([&] { return aud.state(prompt.lease) == LeaseState::Active; }));
        const double ducked = config.trim("media") * 0.25;
        auto seen = [&](uint64_t node, Property p, double v, size_t after) -> long {
            for (size_t i = after; i < rec.observations.size(); ++i) {
                const auto& o = rec.observations[i];
                if (o.node == node && o.property == p && std::fabs(o.value - v) < 1e-4) return long(i);
            }
            return -1;
        };
        CHECK(drive([&] { return seen(navNode, Property::StreamMute, 0, from) >= 0; }));
        const long duck = seen(radioNode, Property::StreamGain, ducked, from);
        const long unmute = seen(navNode, Property::StreamMute, 0, from);
        CHECK(duck >= 0 && duck < unmute);  // the duck is on the radio node before the prompt is heard
        CHECK(aud.release(navApp, prompt.lease, prompt.token, aud.epoch()) == Reason::None);
        CHECK(drive([&] { return seen(radioNode, Property::StreamGain, config.trim("media"), size_t(unmute)) >= 0; }));
        std::printf("PASS PW-10 AUD over the graph: radio node at %.2f before the prompt's unmute; restored on release\n", ducked);

        // A stream under a lease that is already active, as a player's next one: the session
        // manager's hook (played by the recorder's connection) mutes it late. AUD writes
        // after the hook, once, and nothing mutes the stream again.
        const Registered lateReg = aud.registerStream(radioApp, "radio");
        const Response late = aud.request(radioApp, lateReg.stream, lateReg.token, aud.epoch(), FocusMode::Gain);
        CHECK(drive([&] { return aud.state(late.lease) == LeaseState::Active; }));
        Client next("late", "Music", lateReg.token.c_str());
        CHECK(drive([&] { return rec.stream(lateReg.token); }));
        const uint64_t node = rec.stream(lateReg.token)->node;
        auto told = [&] {
            for (const auto& s : known.streams)
                if (s.node == node) return true;
            return false;
        };
        auto session = std::make_unique<Hook>();
        const size_t before = rec.observations.size();
        auto unmarkedNow = [&](uint64_t n) { return std::find(unmarked.begin(), unmarked.end(), n) != unmarked.end(); };
        const uint64_t hook = command(node, Property::StreamMute, 1);
        CHECK(drive([&] { return rec.applyOf(hook) != nullptr; }));
        session->mark(next, node, "other");
        CHECK(!drive(told, 300));  // muted, but by whom: not told of it before the mark
        session->mark(next, node);
        CHECK(drive([&] { return told() && seen(node, Property::StreamMute, 0, before) >= 0; }));
        CHECK(!drive([&] { return rec.mute(node) != 0; }, 300) && !unmarkedNow(node));
        size_t writes = 0;
        for (size_t i = before; i < rec.observations.size(); ++i)
            writes += rec.observations[i].node == node && rec.observations[i].property == Property::StreamMute;
        CHECK(writes == 1);
        // One without a mark: AUD is told in the end, says so, and mutes it itself.
        Client lone("lone", "Music", nullptr);
        CHECK(drive([&] { return rec.appearances.back().app == "lone"; }));
        const uint64_t loneNode = rec.appearances.back().node;
        CHECK(drive([&] { return unmarkedNow(loneNode) && rec.mute(loneNode) == 1; }));
        // A connection made now: the marked stream is in its snapshot, though it is not
        // muted any more; the other comes when nobody has marked it, or when somebody does.
        for (const bool marks : {false, true}) {
            Recorder other;
            PipeWireBackend second;
            second.attach(other);
            std::vector<uint64_t> without;
            second.onUnmarked([&](const StreamInfo& s) { without.push_back(s.node); });
            CHECK(second.start() && waitFor(second, [&] { return !other.restarts.empty(); }));
            auto in = [](const std::vector<StreamInfo>& streams, uint64_t n) {
                return std::any_of(streams.begin(), streams.end(), [&](const StreamInfo& s) { return s.node == n; });
            };
            const auto& first = other.restarts[0].second.streams;
            CHECK(in(first, node) && !in(first, loneNode));
            if (marks) session->mark(lone, loneNode);
            CHECK(waitFor(second, [&] { return in(other.appearances, loneNode); }));
            CHECK((std::find(without.begin(), without.end(), loneNode) != without.end()) == !marks);
        }
        std::printf("PASS PW-12 a stream is AUD's once the session manager's hook has marked it: not when it is only muted, one unmute after it, in a snapshot too; without the mark it is told after 1 s, and reported\n");

        // The session manager restarts: its marks go and come back, each said once; the
        // streams that are known stay as they are, and nobody writes a mute.
        CHECK(marksThere.empty());
        const size_t quiet = rec.observations.size(), reported = unmarked.size();
        session.reset();
        CHECK(drive([&] { return marksThere == std::vector<bool>{false}; }));
        session = std::make_unique<Hook>();
        CHECK(drive([&] { return marksThere == std::vector<bool>{false, true}; }));
        CHECK(!drive([&] { return marksThere.size() != 2 || unmarked.size() != reported; }, 1200));
        for (size_t i = quiet; i < rec.observations.size(); ++i)
            CHECK(rec.observations[i].property != Property::StreamMute);
        CHECK(told() && rec.mute(node) == 0 && rec.mute(loneNode) == 1);
        std::printf("PASS PW-13 the session manager restarts: the marks' loss and return are reported once each, no stream is muted or reported again\n");
    }

    {   // The daemon restarts: a new epoch, the whole graph again; commands for the old one are dropped.
        Client nav("navigation", "Navigation", "tok-nav");
        CHECK(waitFor(pw, [&] { return rec.stream("tok-nav"); }));
        stopDaemon();
        CHECK(waitFor(pw, [&] { return !pw.connected() && !pw.error().empty(); }));
        {   // tried again soon, then backing off (Backoff.h): a call's microphone is set again the sooner
            const auto tried = pw.attempts();
            std::this_thread::sleep_for(std::chrono::milliseconds(400));
            CHECK(pw.attempts() - tried >= 2);   // at 50 and 150 ms (and 350); every 500 ms would be none or one
            std::this_thread::sleep_for(std::chrono::milliseconds(2000));
            CHECK(pw.attempts() - tried <= 10);  // not every 50 ms
        }
        const size_t stale = pw.stale();
        command(rec.stream("tok-nav")->node, Property::StreamGain, 0.5);
        CHECK(pw.stale() == stale + 1);
        {   // This time its sink is no device's.
            std::ifstream in(std::getenv("PW_CONF"));
            std::string conf{std::istreambuf_iterator<char>(in), {}};
            const std::string device = "device.id = 7";
            CHECK(conf.find(device) != std::string::npos);
            conf.erase(conf.find(device), device.size());
            const std::string path = std::string(std::getenv("PIPEWIRE_RUNTIME_DIR")) + "/virtual.conf";
            std::ofstream(path) << conf;
            setenv("PW_CONF", path.c_str(), 1);
        }
        startDaemon();
        CHECK(daemonUp(pw, [&] { return rec.restarts.size() == 2; }));
        CHECK(rec.restarts[1].first == 2 && pw.epoch() == 2);
        CHECK(valueIn(rec.restarts[1].second, Property::MasterGain) == 1.0);  // a fresh daemon's sink
        const uint64_t quiet = command(MasterNode, Property::MasterMute, 1);
        CHECK(waitFor(pw, [&] { return rec.applyOf(quiet); }));
        CHECK(!waitFor(pw, [&] { return pw.masterSoftMute(); }, 200));  // it has no softVolumes to go by
        std::printf("PASS PW-09 daemon restart: restarted(epoch 2) with a fresh snapshot; old-epoch command dropped\n");
    }

    stopDaemon();
    std::printf("PASS IVX-AUD PipeWire backend (host, private daemon, PipeWire %s)\n", pw_get_library_version());
    return 0;
}
