// The stand-in for Nina's node, for the tests: her panel's answers as far as the settings page asks them, which keep what they are given and
// judge nothing; what a test wants to see arrive (`test_long`, `test_miss`); and what was asked of her (`test_asked`), or she does not take (`test_does`).
// The car's software (/api/software) as her answers from UCM would say it, moved by the test (`test_software`). Day and night
// (/api/appearance) as she keeps it, Auto, Light or Dark: what the settings page asks of her (web/system.js); `test_appearance` takes it away.
#include "lib/SettingsPlugin.hh"

#include "model.h"

#include <algorithm>
#include <string_view>
#include <utility>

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

std::string word(bool yes) { return yes ? "true" : "false"; }
std::string settings(const State& s) {
    return "\"dnd\":{\"on\":" + word(s.quiet) + ",\"now\":" + word(s.quiet) + ",\"spans\":" + s.spans + "},\"greet\":" + word(s.greet) + ",\"persona\":\"" + s.look + "\"," + s.weights;
}
// The argument of an action: a JSON string, with the quotes of the JSON in it.
std::string argument(std::string_view body) {
    const std::string_view key = "\"arg\":\"";
    std::string out;
    const auto at = body.find(key);
    for (auto i = at == body.npos ? body.size() : at + key.size(); i < body.size() && body[i] != '"'; ++i) out += body[i] == '\\' && i + 1 < body.size() ? body[++i] : body[i];
    return out;
}
// Those who can be here: she and five who stand in for her, all invented; three have a picture, a drawn one.
std::string drawn(const std::string& name) {
    const std::string hair = name == "Mira" ? "5b3a29" : name == "Teo" ? "2b2b2b" : "b8532a", dress = name == "Mira" ? "2aa198" : name == "Teo" ? "6c71c4" : "859900";
    return "data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 80 100'%3E%3Cpath fill='%23d9c7a8' d='M0 0h80v100H0z'/%3E%3Cpath fill='%23" + hair + "' d='M18 74V34a22 24 0 0 1 44 0v40z'/%3E%3Cpath fill='%23" + dress +
        "' d='M6 100c2-20 16-28 34-28s32 8 34 28z'/%3E%3Cellipse fill='%23e8b998' cx='40' cy='42' rx='15' ry='20'/%3E%3Cpath fill='%23" + hair + "' d='M24 36q4-18 16-18t16 18q-8-10-16-10t-16 10z'/%3E%3C/svg%3E";
}
std::string personas(const State& s) {
    std::string list;
    for (const auto* name : {"nina", "Mira", "Teo", "Ada", "Ivo", "Lena"}) {
        const bool her = name == std::string("nina"), one = s.person == name;
        list += std::string(list.empty() ? "" : ",") + "{\"name\":\"" + name + "\",\"said\":\"" + (her ? "Nina" : name) + "\",\"stands_in\":" + word(!her) + ",\"voice\":\"Alder\",\"alternative\":\"Birch\"" +
                (one && !s.voice.empty() ? ",\"chosen_voice\":\"" + s.voice + "\"" : "") + ",\"moods\":[\"calm\",\"warm\",\"playful\",\"dry\",\"focused\"]" + (one ? ",\"hold\":\"" + s.hold + "\"" : "") +
                (name == std::string("Mira") || name == std::string("Teo") || name == std::string("Ada") ? ",\"picture\":\"" + drawn(name) + "\"" : "") + (her ? ",\"attires\":[\"work\",\"weekend\"],\"attire\":\"" + (s.attire.empty() ? "work" : s.attire) + "\"" : "") + "}";
    }
    return "\"active\":\"" + s.person + "\",\"voices\":[\"Alder\",\"Birch\",\"Cedar\",\"Hazel\",\"Linden\",\"Maple\",\"Rowan\"],\"list\":[" + list + "]";
}
std::string does(const State& s) {
    std::string all;
    for (const auto* one : {"dnd", "dnd_spans", "look", "greet", "temperament", "persona", "persona_voice", "persona_hold", "persona_attire", "bubble", "sample", "louder", "quieter",
                            "bubble_here", "bubble_reset", "noise_filter", "wake_word", "plugin_restart"})
        if (one != s.lacks) all += std::string(all.empty() ? "\"" : ",\"") + one + "\"";
    return "[" + all + "]";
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
                                                   ivx::plugin::Identity{tipc_instance(), "settings", s.start, "0.2.5", ivx::plugin::Model});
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
        fill(out.body, "{\"facts\":{\"personas\":{" + personas(s) + "},\"settings\":{\"personas\":[\"studio:calm\",\"drawing:playful\"]," + settings(s) +
            ",\"market\":{\"available\":[{\"name\":\"recipes\",\"description\":\"What to cook\",\"version\":\"1.0.0\",\"installed\":true}],\"installed\":[{\"name\":\"recipes\",\"marketplace\":\"nina\",\"version\":\"1.0.0\"}],\"marketplaces\":[]}"
            "}},\"prefs\":{\"bubble\":" + s.bubble + ",\"bubble_slope\":0,\"bubble_points\":" + s.points + ",\"wake_word\":" + word(s.wake) + ",\"noise_filter\":" + word(s.noise) +
            "},\"choices\":{\"wake_word\":[\"on\"],\"noise_filter\":[\"on\",\"off\"]},\"does\":" + does(s) + "}");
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
    } else if (path == "/api/do" && has("\"test_asked\"")) {
        std::string said;       // as a JSON string
        for (const char c : std::exchange(s.asked, {})) said += c == '"' ? "\\\"" : std::string(1, c);
        fill(out.body, "{\"asked\":\"" + said + "\"}");
    } else if (path == "/api/do" && has("\"test_does\"")) {
        s.lacks = field(body, "without");
        fill(out.body, "{\"ok\":true}");
    } else if (path == "/api/prefs" && !body.empty()) {
        s.asked += std::string(s.asked.empty() ? "" : "|") + "prefs " + std::string(body);
        if (const auto at = body.find("\"bubble\":"); at != body.npos) s.bubble = std::string(body.substr(at + 9, body.find_first_of(",}", at + 9) - at - 9));
        if (has("\"noise_filter\":")) s.noise = has("\"noise_filter\":true");
        if (has("\"wake_word\":")) s.wake = has("\"wake_word\":true");
        fill(out.body, "{\"ok\":true}");
    } else if (path == "/api/do") {
        const auto action = field(body, "action"), arg = argument(body), value = arg.find(' ') == arg.npos ? std::string() : arg.substr(arg.find(' ') + 1);
        if (does(s).find("\"" + action + "\"") == std::string::npos) {
            out.status = 404;
            fill(out.body, "{\"error\":\"not in the car yet (" + action.substr(0, 40) + ")\"}");
            return out;
        }
        s.asked += std::string(s.asked.empty() ? "" : "|") + action + (arg.empty() ? "" : " " + arg);
        const bool on = arg == "on";
        if (action == "dnd") s.quiet = on;
        else if (action == "greet") s.greet = on;
        else if (action == "dnd_spans") s.spans = arg;
        else if (action == "look") s.look = arg == "auto" ? "" : arg;
        else if (action == "temperament") s.weights = arg == "{}" ? State().weights : arg.substr(1, arg.size() - 2);
        else if (action == "persona") s.person = arg, s.voice = s.hold = s.attire = "";
        else if (action == "persona_voice") s.voice = value == " " ? "" : value;
        else if (action == "persona_hold") s.hold = value;
        else if (action == "persona_attire") s.attire = value;
        else if (action == "louder" || action == "quieter") s.bubble = action == "louder" ? "2" : "1";
        else if (action == "bubble_here") s.points = "[[" + arg + ",0]]";
        else if (action == "bubble_reset") s.points = "[]";
        if (action.rfind("persona", 0) == 0) tell("{\"ev\":\"personas\"," + personas(s) + "}");
        else if (action != "sample") tell();
        fill(out.body, "{\"ok\":true}");
    } else {
        out.status = 404;
    }
    return out;
}

}  // namespace system_nina_settings
