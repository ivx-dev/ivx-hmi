// Navigation (IVX-INF 4.1, INF-T08, INF-T09): offline, of stand-ins. "On lost fix suspend advancing progress and suppress
// invalid prompts. On reroute replace the route revision and invalidate older prompts." "A new query invalidates prior
// results." "A preview never starts guidance." It opens no network: nothing here would send anything to anyone.
#include "lib/NavigationPlugin.hh"

#include "TimerService.hh"
#include "lib/ivx_plugin_codecs.hh"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string_view>

namespace system_navigation {
namespace {

namespace rt = ::theia::runtime;
using namespace system_ivx_plugin;
using std::chrono::milliseconds;

template <size_t N> void put(char (&to)[N], std::string_view from) { to[from.copy(to, N - 1)] = '\0'; }

// The stand-in search's world: invented places, none of them anyone's.
struct Known { const char *id, *name; double latitude, longitude; };
constexpr Known Places[] = {
    {"harbour", "The Harbour", 59.9050, 10.7400}, {"station", "Central Station", 59.9110, 10.7520},
    {"bakery", "Hill Bakery", 59.9300, 10.7600},  {"library", "Old Library", 59.9200, 10.7300},
    {"school", "North School", 59.9400, 10.7700},
};
constexpr uint32_t Ahead = 200;   // metres before a manoeuvre that its prompt is made
constexpr auto PromptLasts = std::chrono::seconds(10);
constexpr double Speed = 13.9;    // m/s, for the duration: 50 km/h
constexpr uint32_t Near = 20;     // metres from the end: there

// Metres on a plane about a's latitude: enough for a town.
std::pair<double, double> metres(Point a, Point b) {
    constexpr double M = 111320;
    return {(b.longitude - a.longitude) * M * std::cos(a.latitude * M_PI / 180), (b.latitude - a.latitude) * M};
}
double length(Point a, Point b) { const auto [x, y] = metres(a, b); return std::hypot(x, y); }

// Along the first road to the destination's longitude, then along the second to it.
Route plan(uint32_t number, Point from, const system_navigation_NavPlace& to) {
    Route r;
    r.number = number;
    r.destination = to.id;
    const Point end{to.latitude, to.longitude}, corner{from.latitude, to.longitude};
    r.points = {from};
    uint32_t at = 0;
    const double first = length(from, corner), second = length(corner, end);
    if (first > 1 && second > 1) {
        const auto [x1, y1] = metres(from, corner);
        const auto [x2, y2] = metres(corner, end);
        system_navigation_NavManoeuvre turn{};
        turn.turn = x1 * y2 - y1 * x2 > 0 ? system_navigation_NavTurn_NavTurn_NAV_LEFT : system_navigation_NavTurn_NavTurn_NAV_RIGHT;
        put(turn.road, y2 > 0 ? "Northway" : "Southway");
        turn.at_m = at = uint32_t(std::lround(first));
        r.points.push_back(corner);
        r.manoeuvres.push_back(turn);
    }
    r.points.push_back(end);
    r.metres = at + uint32_t(std::lround(first > 1 && second > 1 ? second : length(from, end)));
    system_navigation_NavManoeuvre there{};
    there.turn = system_navigation_NavTurn_NavTurn_NAV_ARRIVE;
    put(there.road, to.name);
    there.at_m = r.metres;
    r.manoeuvres.push_back(there);
    return r;
}

// How far along the route the point is: of the nearest point on its legs.
uint32_t along(const Route& r, Point p) {
    double best = 1e18, where = 0, before = 0;
    for (size_t i = 0; i + 1 < r.points.size(); ++i) {
        const auto [lx, ly] = metres(r.points[i], r.points[i + 1]);
        const auto [px, py] = metres(r.points[i], p);
        const double leg = std::hypot(lx, ly), t = leg > 0 ? std::clamp((px * lx + py * ly) / (leg * leg), 0.0, 1.0) : 0;
        const double off = std::hypot(px - t * lx, py - t * ly);
        if (off < best) best = off, where = before + t * leg;
        before += leg;
    }
    return uint32_t(std::lround(where));
}

bool valid(const NavigationPluginState& s) { return s.fixed && Clock::now() < s.fixUntil; }
bool remote(const NavigationPluginState& s) { return s.remote && Clock::now() < s.remoteUntil; }
const system_navigation_NavManoeuvre* next(const NavigationPluginState& s) {
    for (const auto& m : s.route.manoeuvres)
        if (m.at_m > s.travelled) return &m;
    return nullptr;
}

const char* said(NavTurn t) {
    return t == system_navigation_NavTurn_NavTurn_NAV_LEFT ? "Turn left" : t == system_navigation_NavTurn_NavTurn_NAV_RIGHT ? "Turn right" : "Arrive";
}

// Of a valid fix alone: the progress, and the prompt of what comes within reach. An expired fix moves nothing.
void advance(NavigationPluginState& s) {
    if (!s.guiding || !valid(s)) return;
    s.travelled = std::min(along(s.route, s.at), s.route.metres);
    if (s.route.metres - s.travelled <= Near) {
        s.arrived = true;
        s.guiding = false;
        s.prompts.clear();
        return;
    }
    for (uint32_t i = 0; i < s.route.manoeuvres.size(); ++i) {
        const auto& m = s.route.manoeuvres[i];
        if (m.at_m <= s.travelled || m.at_m - s.travelled > Ahead || !s.prompted.insert({s.routeRevision, i}).second) continue;
        Waiting w{};
        w.prompt.route_revision = s.routeRevision;
        w.prompt.number = i;
        w.prompt.turn = m.turn;
        w.prompt.in_m = m.at_m - s.travelled;
        put(w.prompt.words, std::string(said(m.turn)) + " in " + std::to_string((w.prompt.in_m + 5) / 10 * 10) + " metres, onto " + m.road);
        w.until = Clock::now() + PromptLasts;
        s.prompts.push_back(w);
    }
}

// What is not true any more goes: prompts of another route, of a lost fix, expired or passed.
void prune(NavigationPluginState& s) {
    const auto now = Clock::now();
    const bool fix = valid(s);
    s.prompts.erase(std::remove_if(s.prompts.begin(), s.prompts.end(), [&](const Waiting& w) {
        const bool stale = !s.guiding || w.prompt.route_revision != s.routeRevision || now >= w.until ||
                           s.route.manoeuvres[w.prompt.number].at_m <= s.travelled;
        // Of a lost fix alone, not said: when the fix is back and the manoeuvre still ahead, it is made again (VAL-IT33:
        // local guidance goes on). Stale for any other reason it is gone for good (AUD-T20: never said late).
        if (!fix && !stale) s.prompted.erase({w.prompt.route_revision, w.prompt.number});
        return stale || !fix;
    }), s.prompts.end());
}

void fill(NavigationState& m, const Route& r) {
    m.preview = r.number;
    put(m.destination, r.destination);
    m.distance_m = r.metres;
    m.duration_s = uint32_t(std::lround(r.metres / Speed));
    put(m.data_version, "stand-in 1");
}

NavigationState whole(const NavigationPluginState& s) {
    NavigationState m{};
    m.has_stamp = true;
    put(m.stamp.start, s.start);
    m.stamp.revision = s.revision;
    m.stamp.active = s.guiding;
    m.phase = s.guiding ? system_navigation_NavPhase_NavPhase_NAV_GUIDING : s.arrived ? system_navigation_NavPhase_NavPhase_NAV_ARRIVED
              : s.preview.number ? system_navigation_NavPhase_NavPhase_NAV_PREVIEW : system_navigation_NavPhase_NavPhase_NAV_BROWSING;
    m.fix = !s.fixed ? system_navigation_NavFixState_NavFixState_NAV_FIX_NONE : valid(s) ? system_navigation_NavFixState_NavFixState_NAV_FIX_VALID
                                                                                        : system_navigation_NavFixState_NavFixState_NAV_FIX_EXPIRED;
    m.latitude = s.at.latitude;
    m.longitude = s.at.longitude;
    m.query = s.query;
    put(m.searched, s.searched);
    m.found = s.found;
    for (const auto& p : s.results)
        if (m.results_count < std::size(m.results)) m.results[m.results_count++] = p;
    if (s.guiding || s.arrived) {
        fill(m, s.route);
        m.route_revision = s.routeRevision;
        m.travelled_m = s.travelled;
        m.remaining_m = s.route.metres - s.travelled;
    } else if (s.preview.number) fill(m, s.preview);
    if (const auto* n = s.guiding ? next(s) : nullptr) {
        m.has_next = true;
        m.next = *n;
        if (remote(s) && valid(s)) {  // VAL-IT33: no cue of a place it does not know it is at; back with the fix
            m.remote = true;
            m.has_remote_cue = true;
            m.remote_cue = *n;
        }
    }
    return m;
}

void arm(NavigationPlugin& node, const NavigationPluginState& s) {  // at the next moment that changes what is true
    auto when = Clock::time_point::max();
    if (valid(s)) when = std::min(when, s.fixUntil);
    if (remote(s)) when = std::min(when, s.remoteUntil);
    for (const auto& w : s.prompts) when = std::min(when, w.until);
    if (when == Clock::time_point::max()) return;
    const auto ms = std::chrono::duration_cast<milliseconds>(when - Clock::now()).count();
    rt::process_timers().send_after(uint32_t(std::max<long long>(1, ms + 1)), node, "check");
}

void tell(NavigationPlugin& node, NavigationPluginState& s) {
    prune(s);
    ++s.revision;
    node.broadcast_events_navigation_state(whole(s));
    arm(node, s);
}

NavigationAnswer answer(PluginReason reason, NavigationPlugin& node, NavigationPluginState& s) {
    if (reason == PLUGIN_OK) tell(node, s);
    NavigationAnswer m{};
    m.reason = reason;
    m.has_state = true;
    m.state = whole(s);
    return m;
}

bool range(double v, double most) { return std::isfinite(v) && v >= -most && v <= most; }

}  // namespace

void NavigationPlugin::init(NavigationPluginState& s) {
    s.start = ivx::plugin::newStart();
    pg_watch<NavigationState>([this] { rt::post_info(*this, "listeners"); });
    s.attach = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Core, ivx::plugin::Identity{tipc_instance(), "navigation", s.start, "0.1.0", ""});
}

void NavigationPlugin::handle_info(const char* info, NavigationPluginState& s) {
    const std::string_view what = info;
    if (what == "listeners") broadcast_events_navigation_state(whole(s));
    if (what == "check") tell(*this, s);  // a fix, a remote cue or a prompt has expired
}

NavigationState NavigationPlugin::handle_call(const NavigationNow&, NavigationPluginState& s) {
    prune(s);
    return whole(s);
}

NavPromptAnswer NavigationPlugin::handle_call(const NavPromptNext&, NavigationPluginState& s) {
    prune(s);  // checked again now, however long the focus took
    NavPromptAnswer m{};
    m.reason = s.prompts.empty() ? PLUGIN_NO_SUCH : PLUGIN_OK;
    if (!s.prompts.empty()) {
        m.has_prompt = true;
        m.prompt = s.prompts.front().prompt;
        s.prompts.erase(s.prompts.begin());
    }
    return m;
}

NavigationAnswer NavigationPlugin::handle_call(const NavFix& m, NavigationPluginState& s) {
    if (!range(m.latitude, 90) || !range(m.longitude, 180) || !m.lasts_ms || m.lasts_ms > 60000) return answer(PLUGIN_INVALID, *this, s);
    s.fixed = true;
    s.at = {m.latitude, m.longitude};
    s.fixUntil = Clock::now() + milliseconds(m.lasts_ms);
    advance(s);
    return answer(PLUGIN_OK, *this, s);
}

NavigationAnswer NavigationPlugin::handle_call(const NavSearch& m, NavigationPluginState& s) {
    if (!m.query[0]) return answer(PLUGIN_INVALID, *this, s);
    ++s.query;  // what was asked before is not the question any more
    s.searched = m.query;
    s.found = false;
    s.results.clear();
    return answer(PLUGIN_OK, *this, s);
}

NavigationAnswer NavigationPlugin::handle_call(const NavSearchDone& m, NavigationPluginState& s) {
    if (m.query != s.query || s.found) return answer(PLUGIN_REFUSED, *this, s);  // late, of a question overtaken
    std::string asked = s.searched;
    for (auto& c : asked) c = char(std::tolower(static_cast<unsigned char>(c)));
    for (const auto& k : Places) {
        std::string name = k.name;
        for (auto& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (name.find(asked) == std::string::npos) continue;
        system_navigation_NavPlace p{};
        put(p.id, k.id);
        put(p.name, k.name);
        p.latitude = k.latitude;
        p.longitude = k.longitude;
        s.results.push_back(p);
    }
    s.found = true;
    return answer(PLUGIN_OK, *this, s);
}

NavigationAnswer NavigationPlugin::handle_call(const NavPreviewAsk& m, NavigationPluginState& s) {
    const auto p = std::find_if(s.results.begin(), s.results.end(), [&](const auto& one) { return std::string_view(one.id) == m.place; });
    if (!s.found || p == s.results.end()) return answer(PLUGIN_NO_SUCH, *this, s);  // of the current search alone
    if (!valid(s)) return answer(PLUGIN_REFUSED, *this, s);  // no origin
    s.preview = plan(++s.routes, s.at, *p);
    s.arrived = false;
    return answer(PLUGIN_OK, *this, s);
}

NavigationAnswer NavigationPlugin::handle_call(const NavStart& m, NavigationPluginState& s) {
    if (!m.preview || m.preview != s.preview.number) return answer(PLUGIN_NO_SUCH, *this, s);
    s.route = s.preview;
    s.preview = {};
    s.guiding = true;
    s.arrived = false;
    ++s.routeRevision;
    s.travelled = 0;
    advance(s);
    return answer(PLUGIN_OK, *this, s);
}

NavigationAnswer NavigationPlugin::handle_call(const NavReroute&, NavigationPluginState& s) {
    if (!s.guiding) return answer(PLUGIN_NO_SUCH, *this, s);
    if (!valid(s)) return answer(PLUGIN_REFUSED, *this, s);
    const auto to = std::find_if(std::begin(Places), std::end(Places), [&](const Known& k) { return s.route.destination == k.id; });
    system_navigation_NavPlace p{};
    put(p.id, to->id);
    put(p.name, to->name);
    p.latitude = to->latitude;
    p.longitude = to->longitude;
    s.route = plan(++s.routes, s.at, p);
    ++s.routeRevision;
    s.travelled = 0;
    advance(s);
    return answer(PLUGIN_OK, *this, s);
}

NavigationAnswer NavigationPlugin::handle_call(const NavStop&, NavigationPluginState& s) {
    s.guiding = s.arrived = false;
    s.preview = s.route = {};
    s.prompts.clear();
    return answer(PLUGIN_OK, *this, s);
}

NavigationAnswer NavigationPlugin::handle_call(const NavRemote& m, NavigationPluginState& s) {
    if (m.on && (!m.lasts_ms || m.lasts_ms > 60000)) return answer(PLUGIN_INVALID, *this, s);
    s.remote = m.on;
    s.remoteUntil = Clock::now() + milliseconds(m.lasts_ms);
    return answer(PLUGIN_OK, *this, s);
}

}  // namespace system_navigation
