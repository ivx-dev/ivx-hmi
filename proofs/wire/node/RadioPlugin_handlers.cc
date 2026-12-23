// The radio's node (step 1's spike). What is the radio's own here is the table of its operations; the rest is what
// step 2 puts into the common library.
#include "lib/RadioPlugin.hh"

#include "trace.h"
#include "typed.h"

#include "TimerService.hh"

#include <chrono>
#include <fstream>
#include <iterator>

namespace typed {
// The stamp's two members stand at the top of the module's document.
inline bool member(std::string_view doc, const char*, system_ivxlayer_PluginStamp& to) {
    to.reason = system_ivxlayer_PluginReason_PluginReason_PLUGIN_OK;
    return member(doc, "start", to.start) && member(doc, "revision", to.revision);
}
}
TYPED_MESSAGE(system_ivxlayer_RadioState)
TYPED_MESSAGE(system_ivxlayer_RadioStation)
TYPED_MESSAGE(system_ivxlayer_RadioStations)

namespace system_ivxlayer {
namespace {
constexpr const char* kPlugin = "web-radio";  // the manifest's name; never the module's word
using ::wire::trace;
using PluginReason = system_ivxlayer_PluginReason;

template <size_t N> bool text(char (&to)[N], std::string_view from) {
    const bool fits = from.size() < N;
    if (fits) { std::memcpy(to, from.data(), from.size()); to[from.size()] = 0; }
    return fits;
}

bool focus(RadioPluginState& s, std::string_view op, std::string_view arg, std::string* answer) {
    trace("radio", "module_audio", "\"op\":\"%s\",\"arg\":\"%s\"", std::string(op).c_str(), std::string(arg).c_str());
    *answer = "{}";
    if (op == "intent" || op == "state") return true;  // not in the model's stand-in of the audio port
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (!s.audio) {
            auto ref = std::make_unique<netgraph::AudioServiceExampleRef>();
            if (!ref->connect(300)) break;
            s.audio = std::move(ref);
        }
        if (op == "focus") {
            FocusRequest q{};
            text(q.plugin, kPlugin);
            text(q.stream, "main");
            const auto r = ::theia::runtime::call<FocusLease>(*s.audio, q, 0, 1000);
            if (r.tag == ::theia::runtime::CallTag::Reply) {
                s.lease = r.reply.lease;
                *answer = r.reply.state == 1 ? R"({"state":"granted"})" : R"({"state":"waiting"})";
                return true;
            }
        } else {
            FocusRelease q{};
            text(q.plugin, kPlugin);
            q.lease = s.lease;
            if (::theia::runtime::call<FocusReleased>(*s.audio, q, 0, 1000).tag == ::theia::runtime::CallTag::Reply) return true;
        }
        s.audio.reset();
    }
    *answer = "audio: no audio service here";
    return false;
}

void load(RadioPluginState& s) {
    ++s.starts;
    const auto a = s.module->load();
    trace("radio", "module_loaded", "\"starts\":%u,\"ok\":%s,\"why\":\"%s\"", s.starts, a.what == ModuleAnswer::Done ? "true" : "false", a.text.c_str());
}

RadioState stateOf(RadioPluginState& s);

// What the module told while it was called, to everybody who listens; and a fault answered with a fresh module.
void after(RadioPlugin& node, RadioPluginState& s, const ModuleAnswer& a) {
    if (a.what == ModuleAnswer::Fault) {
        trace("radio", "module_fault", "\"why\":\"%s\"", a.text.c_str());
        load(s);
        s.told.clear();
        const auto now = stateOf(s);
        node.broadcast_events_radio_state(now);
    }
    for (const auto& event : s.told) {
        const auto kind = json::at(event, "kind"), data = json::at(event, "data");
        if (!kind || !data || kind->text != "\"radio_state\"") continue;
        RadioState m{};
        if (!fill(data->text, m)) { trace("radio", "contract", "\"where\":\"radio_state\""); continue; }
        m.stamp.module_starts = s.starts;
        node.broadcast_events_radio_state(m);
        trace("radio", "event_sent", "\"start\":\"%s\",\"revision\":%llu,\"to\":%zu", m.stamp.start, (unsigned long long)m.stamp.revision, node.pg_members<RadioState>().size());
    }
    s.told.clear();
}

PluginReason reason(const ModuleAnswer& a, int status) {
    if (a.what == ModuleAnswer::Fault) return system_ivxlayer_PluginReason_PluginReason_PLUGIN_FAULT;
    if (status == 400) return system_ivxlayer_PluginReason_PluginReason_PLUGIN_INVALID;
    if (status == 404) return system_ivxlayer_PluginReason_PluginReason_PLUGIN_NO_SUCH;
    return status == 200 ? system_ivxlayer_PluginReason_PluginReason_PLUGIN_OK : system_ivxlayer_PluginReason_PluginReason_PLUGIN_REFUSED;
}

RadioState stateOf(RadioPluginState& s) {
    RadioState m{};
    int status;
    const auto a = s.module->ui("GET", "/ui/state", "", &status);
    m.has_stamp = true;
    if (reason(a, status) == system_ivxlayer_PluginReason_PluginReason_PLUGIN_OK && !fill(a.text, m)) { m = {}; m.has_stamp = true; m.stamp.reason = system_ivxlayer_PluginReason_PluginReason_PLUGIN_CONTRACT; }
    else if (status != 200) m.stamp.reason = reason(a, status);
    m.stamp.module_starts = s.starts;
    return m;
}

RadioAnswer act(RadioPlugin& node, RadioPluginState& s, const char* path, const std::string& body) {
    int status;
    const auto a = s.module->ui("POST", path, body, &status);
    RadioAnswer r{};
    r.reason = reason(a, status);
    if (r.reason != system_ivxlayer_PluginReason_PluginReason_PLUGIN_OK) {
        const auto e = json::at(a.text, "error");
        text(r.error, (e && e->kind == json::Kind::String ? *json::unquoted(*e) : a.text).substr(0, sizeof r.error - 1));
    }
    after(node, s, a);
    r.has_state = true;
    r.state = stateOf(s);
    trace("radio", "acted", "\"path\":\"%s\",\"reason\":%d,\"start\":\"%s\",\"revision\":%llu", path, int(r.reason), r.state.stamp.start, (unsigned long long)r.state.stamp.revision);
    return r;
}

std::string quoted(const char* s) {
    std::string out = "\"";
    for (; *s; ++s) {
        if (*s == '"' || *s == '\\') out += '\\';
        if (static_cast<unsigned char>(*s) >= 0x20) out += *s;
    }
    return out + '"';
}
}


void RadioPlugin::init(RadioPluginState& s) {
    ModuleConfig c;
    std::ifstream f(::wire::folder() + "nina-radio.wasm", std::ios::binary);
    c.wasm.assign(std::istreambuf_iterator<char>(f), {});
    c.services["mpd"] = ::wire::folder() + "mpd.sock";
    c.call_ms = 2000;  // the manifest says 5000; shorter for the spike's steps
    c.now_ms = [] { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); };
    c.log = [this](std::string_view t) { log().info(std::string(t).c_str()); };
    c.tell = [&s](std::string_view action, std::string_view arg) { if (action == "plugin_event") s.told.emplace_back(arg); };
    c.audio = [&s](std::string_view op, std::string_view arg, std::string* answer) { return focus(s, op, arg, answer); };
    s.module = std::make_unique<Module>(std::move(c));
    load(s);
    // Somebody new listens: the state again, so nobody waits for the next change.
    const auto g = pg_watch<RadioState>([this] { ::theia::runtime::post_info(*this, "joined"); });
    trace("radio", "init", "\"group\":%s,\"start\":\"%s\"", g.ok ? "true" : "false", stateOf(s).stamp.start);
    ::theia::runtime::send_after(::theia::runtime::process_timers(), 1000, *this, "tick");
}

void RadioPlugin::handle_info(const char* info, RadioPluginState& s) {
    if (std::string_view(info) == "joined") {
        trace("radio", "joined", "\"members\":%zu", pg_members<RadioState>().size());
        broadcast_events_radio_state(stateOf(s));
        return;
    }
    ::theia::runtime::send_after(::theia::runtime::process_timers(), 1000, *this, "tick");
    after(*this, s, s.module->tick());
}

void RadioPlugin::handle_cast(const FocusDecision& d, RadioPluginState& s) {
    if (std::string_view(d.plugin) != kPlugin) return;  // every listener gets every decision
    const char* event = d.state == 1 ? R"({"event":"granted"})" : d.state == 5 ? R"({"event":"paused"})" : d.state == 6 ? R"({"event":"resumed","resume":true})" : R"({"event":"lost","why":"the car took it"})";
    trace("radio", "decision", "\"state\":%u", d.state);
    after(*this, s, s.module->audioEvent(event));
}

RadioState RadioPlugin::handle_call(const RadioStateRead&, RadioPluginState& s) { return stateOf(s); }

RadioStations RadioPlugin::handle_call(const RadioStationsRead&, RadioPluginState& s) {
    RadioStations m{};
    int status;
    const auto a = s.module->ui("GET", "/ui/stations", "", &status);
    m.has_stamp = true;
    if (status != 200) m.stamp.reason = reason(a, status);
    else if (!fill(a.text, m)) { m = {}; m.has_stamp = true; m.stamp.reason = system_ivxlayer_PluginReason_PluginReason_PLUGIN_CONTRACT; }
    m.stamp.module_starts = s.starts;
    return m;
}

RadioAnswer RadioPlugin::handle_call(const RadioPlay& q, RadioPluginState& s) { return act(*this, s, "/ui/play", "{\"station\":" + quoted(q.station) + "}"); }
RadioAnswer RadioPlugin::handle_call(const RadioNext&, RadioPluginState& s) { return act(*this, s, "/ui/next", "{}"); }
RadioAnswer RadioPlugin::handle_call(const RadioStop&, RadioPluginState& s) { return act(*this, s, "/ui/stop", "{}"); }

ToolNames RadioPlugin::handle_call(const ToolsQuery&, RadioPluginState&) {
    ToolNames m{};
    m.reason = system_ivxlayer_PluginReason_PluginReason_PLUGIN_OK;
    text(m.plugin, kPlugin);
    text(m.version, "0.2.1");
    for (const char* n : {"radio_stations", "radio_now", "radio_play", "radio_next", "radio_stop"}) text(m.names[m.names_count++], n);
    return m;
}
ToolInfo RadioPlugin::handle_call(const ToolQuery& q, RadioPluginState&) {
    ToolInfo m{};  // the manifest's words: step 2
    m.reason = system_ivxlayer_PluginReason_PluginReason_PLUGIN_NO_SUCH;
    text(m.name, q.name);
    return m;
}
ToolResult RadioPlugin::handle_call(const ToolCall& q, RadioPluginState& s) {
    ToolResult m{};
    m.call_id = q.call_id;
    const auto a = s.module->tool(q.name, q.arguments);
    m.reason = a.what == ModuleAnswer::Done ? system_ivxlayer_PluginReason_PluginReason_PLUGIN_OK : a.what == ModuleAnswer::Refused ? system_ivxlayer_PluginReason_PluginReason_PLUGIN_REFUSED : system_ivxlayer_PluginReason_PluginReason_PLUGIN_FAULT;
    if (!text(m.text, a.text)) { m.reason = system_ivxlayer_PluginReason_PluginReason_PLUGIN_TOO_LARGE; m.needs = uint32_t(a.text.size()); }
    after(*this, s, a);
    trace("radio", "tool", "\"name\":\"%s\",\"reason\":%d", q.name, int(m.reason));
    return m;
}
}
