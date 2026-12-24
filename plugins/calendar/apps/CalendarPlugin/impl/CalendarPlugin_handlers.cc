// The stand-in for Nina's node, for the tests. The events are a file's, IVX_CALENDAR_STANDIN: a JSON list in Live's form, or
// a sentence, which is then her "no". One that is added comes after them until the process ends.
#include "lib/CalendarPlugin.hh"

#include "model.h"

#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string_view>

namespace system_nina_calendar {
namespace {

using State = CalendarPluginState;

template <size_t N> void put(char (&to)[N], std::string_view from) { to[from.copy(to, N - 1)] = '\0'; }
template <class B> void fill(B& to, std::string_view from) { to.size = pb_size_t(from.copy(reinterpret_cast<char*>(to.bytes), sizeof to.bytes)); }

// What the page sends is JSON in a string of JSON.
std::string part(std::string_view body, const std::string& name) {
    const auto key = "\\\"" + name + "\\\":";
    auto at = body.find(key);
    if (at == body.npos) return {};
    at += key.size();
    const bool text = body.substr(at, 2) == "\\\"";
    if (text) at += 2;
    return std::string(body.substr(at, body.find_first_of(text ? "\\" : ",}", at) - at));
}
PageState whole(const State& s) {
    PageState m{};
    m.has_stamp = true;
    put(m.stamp.start, s.start);
    m.stamp.revision = 1;
    m.plugin = CalendarPlugin::kTipcInstance;
    return m;
}

}  // namespace

void CalendarPlugin::init(State& s) {
    s.start = ivx::plugin::newStart();
    pg_watch<PageState>([this] { ::theia::runtime::post_info(*this, "listeners"); });
    pg_watch<PageEvent>();
    s.core = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Core,
                                                   ivx::plugin::Identity{tipc_instance(), "calendar", s.start, "0.1.0", ivx::plugin::Model});
}

void CalendarPlugin::handle_info(const char*, State& s) { broadcast_events_page_state(whole(s)); }

PageState CalendarPlugin::handle_call(const PageNow&, State& s) { return whole(s); }

PageAnswer CalendarPlugin::handle_call(const PageCall& m, State& s) {
    PageAnswer out{};
    const std::string_view path = m.path, body(reinterpret_cast<const char*>(m.body.bytes), m.body.size);
    const auto has = [&](const char* what) { return body.find(what) != body.npos; };
    const char* file = std::getenv("IVX_CALENDAR_STANDIN");
    std::ifstream in(file ? file : "");
    std::string events{std::istreambuf_iterator<char>(in), {}};
    if (events.empty()) events = "[]";
    out.status = 200;
    if (path != "/api/do" || !(has("\"calendar_read\"") || has("\"calendar_add\""))) {
        out.status = 404;
    } else if (events[0] != '[') {
        fill(out.body, "{\"error\":\"" + events + "\"}");
    } else {
        if (has("\"calendar_add\""))
            s.added += ",{\"date\":\"" + part(body, "date") + "\",\"time\":\"" + part(body, "start") + "\",\"end\":\"" + part(body, "end") + "\",\"title\":\"" + part(body, "title") + "\"}";
        events.pop_back();
        auto all = events + s.added + "]";
        if (all.compare(0, 2, "[,") == 0) all.erase(1, 1);
        auto e = std::make_unique<PageEvent>();
        put(e->start, s.start);
        put(e->name, "ev");
        e->plugin = kTipcInstance;
        e->number = ++s.number;
        fill(e->body, "{\"ev\":\"calendar\",\"calendar\":\"Family\",\"from\":\"" + part(body, "from") + "\",\"days\":" + part(body, "days") + ",\"events\":" + all + "}");
        broadcast_events_page_event(*e);
        fill(out.body, "{\"ok\":true}");
    }
    return out;
}

}  // namespace system_nina_calendar
