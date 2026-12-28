// The stand-in for Nina's node, for the tests: her panel's answers as far as her settings card asks them, for "do not
// disturb" and her greeting, and her state for all five; and what a test wants to see arrive: `test_long`, `test_miss`.
// The car's software (/api/software) as her answers from UCM would say it, moved by the test (`test_software`). Day and night
// (/api/appearance) as she keeps it, Auto, Light or Dark: what the settings card asks of her (car.js); `test_appearance` takes it away.
#include "lib/SettingsPlugin.hh"

#include "model.h"

#include <string_view>

namespace system_nina_settings {
namespace {

using State = SettingsPluginState;

template <size_t N> void put(char (&to)[N], std::string_view from) { to[from.copy(to, N - 1)] = '\0'; }
template <class B> void fill(B& to, std::string_view from) { to.size = pb_size_t(from.copy(reinterpret_cast<char*>(to.bytes), sizeof to.bytes)); }

// A string field of a flat JSON object, as a test writes it ("" none).
std::string field(std::string_view body, const std::string& name) {
    const auto key = "\"" + name + "\":\"";
    const auto at = body.find(key);
    if (at == body.npos) return {};
    const auto from = at + key.size(), to = body.find('"', from);
    return std::string(body.substr(from, to == body.npos ? 0 : to - from));
}
std::string software(const State& s) {
    return "{\"valid\":" + s.valid + ",\"runs\":\"" + s.runs + "\",\"offered\":\"" + s.offered + "\",\"step\":\"" + s.step + "\",\"reason\":\"" + s.reason +
           "\",\"checked_at\":1798360000,\"at\":1798360005" + (s.parked.empty() ? "" : ",\"parked\":" + s.parked) + "}";
}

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
                                                   ivx::plugin::Identity{tipc_instance(), "settings", s.start, "0.1.1", ivx::plugin::Model});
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
    } else if (path == "/api/software" && s.silent) {
        out.status = 503;
        fill(out.body, "{\"error\":\"the update service does not answer\"}");
    } else if (path == "/api/software" && has("\"do\":\"state\"")) {
        fill(out.body, software(s));
    } else if (path == "/api/software" && has("\"do\":\"check\"")) {
        s.step = "checking";
        fill(out.body, "{\"accepted\":true,\"reason\":\"\"}");
    } else if (path == "/api/software" && has("\"do\":\"install\"")) {
        const bool refused = !s.refuse.empty() || field(body, "release") != s.offered;
        if (!refused) s.step = "downloading";
        fill(out.body, std::string("{\"accepted\":") + (refused ? "false" : "true") + ",\"reason\":\"" + (refused ? (s.refuse.empty() ? "not the release offered" : s.refuse) : "") + "\"}");
    } else if (path == "/api/appearance" && !s.appearanceMissing && has("\"do\":\"state\"")) {
        fill(out.body, "{\"choice\":\"" + s.choice + "\"}");
    } else if (path == "/api/appearance" && !s.appearanceMissing && has("\"do\":\"set\"")) {
        const auto choice = field(body, "choice");
        const bool known = choice == "auto" || choice == "light" || choice == "dark";
        if (known) s.choice = choice;
        fill(out.body, known ? "{\"done\":true,\"choice\":\"" + s.choice + "\"}" : std::string("{\"done\":false,\"reason\":\"not one of auto, light and dark\"}"));
    } else if (path == "/api/do" && has("\"test_appearance\"")) {
        s.appearanceMissing = has("\"missing\":true");
        fill(out.body, "{\"ok\":true}");
    } else if (path == "/api/do" && has("\"test_software\"")) {
        for (const char* name : {"step", "runs", "offered", "reason", "parked", "refuse", "valid"}) {
            const auto key = std::string("\"") + name + "\":\"";
            if (body.find(key) != body.npos) {
                auto& to = std::string_view(name) == "step" ? s.step : std::string_view(name) == "runs" ? s.runs : std::string_view(name) == "offered" ? s.offered
                         : std::string_view(name) == "reason" ? s.reason : std::string_view(name) == "parked" ? s.parked : std::string_view(name) == "valid" ? s.valid : s.refuse;
                to = field(body, name);
            }
        }
        s.silent = has("\"silent\":true");
        fill(out.body, "{\"ok\":true}");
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
