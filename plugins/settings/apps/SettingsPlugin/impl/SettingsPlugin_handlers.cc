// The stand-in for Nina's node, for the tests: her panel's answers as far as her settings card asks them, for "do not
// disturb" and her greeting, and her state for all five; and what a test wants to see arrive: `test_long`, `test_miss`.
#include "lib/SettingsPlugin.hh"

#include "model.h"

#include <string_view>

namespace system_nina_settings {
namespace {

using State = SettingsPluginState;

template <size_t N> void put(char (&to)[N], std::string_view from) { to[from.copy(to, N - 1)] = '\0'; }
template <class B> void fill(B& to, std::string_view from) { to.size = pb_size_t(from.copy(reinterpret_cast<char*>(to.bytes), sizeof to.bytes)); }

std::string settings(const State& s) {
    return std::string("\"dnd\":{\"on\":") + (s.quiet ? "true" : "false") + ",\"spans\":[]},\"greet\":" + (s.greet ? "true" : "false");
}
PageState whole(const State& s) {
    PageState m{};
    m.has_stamp = true;
    put(m.stamp.start, s.start);
    m.stamp.revision = 1;
    m.plugin = SettingsPlugin::kTipcInstance;
    return m;
}

}  // namespace

void SettingsPlugin::init(State& s) {
    s.start = ivx::plugin::newStart();
    pg_watch<PageState>([this] { ::theia::runtime::post_info(*this, "listeners"); });
    pg_watch<PageEvent>();
    s.core = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Core,
                                                   ivx::plugin::Identity{tipc_instance(), "settings", s.start, "0.1.0", ivx::plugin::Model});
}

void SettingsPlugin::handle_info(const char*, State& s) { broadcast_events_page_state(whole(s)); }

PageState SettingsPlugin::handle_call(const PageNow&, State& s) { return whole(s); }

PageAnswer SettingsPlugin::handle_call(const PageCall& m, State& s) {
    PageAnswer out{};
    const std::string_view path = m.path, body(reinterpret_cast<const char*>(m.body.bytes), m.body.size);
    const auto has = [&](const char* what) { return body.find(what) != body.npos; };
    const auto tell = [&](const std::string& more = {}) {
        auto e = std::make_unique<PageEvent>();
        put(e->start, s.start);
        put(e->name, "ev");
        // Those of another card come to every view: none may take it for its own.
        e->plugin = 12;
        e->number = 1;
        fill(e->body, "{\"ev\":\"settings\",\"dnd\":{\"on\":true},\"greet\":true,\"wrong\":true}");
        broadcast_events_page_event(*e);
        e->plugin = kTipcInstance;
        e->number = ++s.number;
        fill(e->body, more.empty() ? "{\"ev\":\"settings\"," + settings(s) + "}" : more);
        broadcast_events_page_event(*e);
    };
    out.status = 200;
    if (path == "/api/state" && body.empty()) {
        fill(out.body, "{\"facts\":{\"personas\":{\"active\":\"nina\",\"voices\":[],\"list\":[{\"name\":\"nina\",\"said\":\"Nina\",\"voice\":\"Aoede\",\"moods\":[\"calm\"]}]},\"settings\":{\"personas\":[\"nina:calm\"],\"persona\":\"\"," + settings(s) + ",\"task_models\":{\"all\":[\"google/one\",\"google/two\"],\"active\":[\"google/one\"],\"thinking\":\"low\"}"
            ",\"market\":{\"available\":[{\"name\":\"recipes\",\"description\":\"What to cook\",\"version\":\"1.0.0\",\"installed\":true}],\"installed\":[{\"name\":\"recipes\",\"marketplace\":\"nina\",\"version\":\"1.0.0\"}],\"marketplaces\":[]}"
            "}},\"prefs\":{\"bubble\":1.5,\"bubble_slope\":0},\"choices\":{},\"does\":[\"dnd\",\"dnd_spans\",\"look\",\"greet\",\"persona\",\"persona_voice\",\"bubble\",\"sample\",\"task_models\",\"plugin_enable\"]}");
    } else if (path == "/api/do" && has("\"test_long\"")) {
        tell("{\"ev\":\"x\",\"long\":\"" + std::string(39970, 'x') + "\"}");
        fill(out.body, "{\"long\":\"" + std::string(39980, 'x') + "\"}");
    } else if (path == "/api/do" && has("\"test_miss\"")) {
        s.greet = true;
        s.number += 1;  // the one that nobody hears
        tell();
        fill(out.body, "{\"ok\":true}");
    } else if (path == "/api/do" && (has("\"dnd\"") || has("\"greet\""))) {
        (has("\"dnd\"") ? s.quiet : s.greet) = has("\"arg\":\"on\"");
        tell();
        fill(out.body, "{\"ok\":true}");
    } else {
        out.status = 404;
    }
    return out;
}

}  // namespace system_nina_settings
