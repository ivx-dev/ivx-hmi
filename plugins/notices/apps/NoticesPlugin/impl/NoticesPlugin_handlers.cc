// Notices (IVX-INF 4.6, INF-T15): kept until dismissed, withdrawn or expired; presented only while valid, checked again
// when the presenter asks; dismissed once; a ring's dismissal is the notice's alone. Nothing here acts on a notice's
// actions: they are references, each its owner's to check.
#include "lib/NoticesPlugin.hh"

#include "TimerService.hh"
#include "lib/ivx_plugin_codecs.hh"

#include <algorithm>
#include <string_view>

namespace system_notices {
namespace {

namespace rt = ::theia::runtime;
using namespace system_ivx_plugin;

constexpr size_t Most = 32;                     // held at once, of all profiles
constexpr uint32_t Longest = 24 * 3600 * 1000;  // a notice lasts at most a day

template <size_t N> void put(char (&to)[N], std::string_view from) { to[from.copy(to, N - 1)] = '\0'; }
template <size_t N> bool given(const char (&v)[N]) { return v[0] != '\0'; }
bool same(const char* a, const char* b) { return std::string_view(a) == b; }
template <class If> void drop(std::vector<Held>& held, If gone) { held.erase(std::remove_if(held.begin(), held.end(), gone), held.end()); }  // C++17

bool valid(const system_notices_Notice& n) {
    const bool level = n.level >= system_notices_NoticeLevel_NoticeLevel_NOTICE_INFO && n.level <= system_notices_NoticeLevel_NoticeLevel_NOTICE_URGENT;
    const bool kind = n.kind == system_notices_NoticeKind_NoticeKind_NOTICE_PLAIN || n.kind == system_notices_NoticeKind_NoticeKind_NOTICE_RING;
    const bool sensitivity = n.sensitivity == system_notices_NoticeSensitivity_NoticeSensitivity_NOTICE_PUBLIC ||
                             n.sensitivity == system_notices_NoticeSensitivity_NoticeSensitivity_NOTICE_PRIVATE;
    return given(n.id) && given(n.producer) && given(n.key) && given(n.profile) && n.lasts_ms > 0 && n.lasts_ms <= Longest && level && kind &&
           sensitivity && (given(n.title) || given(n.words));
}

// What has expired is gone, before anything is read or presented: said again each time, not only by the timer.
bool purge(NoticesPluginState& s) {
    const auto now = Clock::now();
    const auto before = s.held.size();
    drop(s.held, [&](const Held& h) { return h.until <= now; });
    return s.held.size() != before;
}

// Of this profile, the most urgent first, and of two as urgent the older.
std::vector<const Held*> current(const NoticesPluginState& s) {
    std::vector<const Held*> out;
    for (const auto& h : s.held)
        if (same(h.notice.profile, s.profile.c_str())) out.push_back(&h);
    std::sort(out.begin(), out.end(), [](const Held* a, const Held* b) {
        return a->notice.level != b->notice.level ? a->notice.level > b->notice.level : a->order < b->order;
    });
    return out;
}

NoticesState whole(const NoticesPluginState& s) {
    NoticesState m{};
    m.has_stamp = true;
    put(m.stamp.start, s.start);
    m.stamp.revision = s.revision;
    put(m.profile, s.profile);
    for (const auto* h : current(s)) {
        if (m.notices_count == std::size(m.notices)) break;
        m.notices[m.notices_count++] = h->notice;
    }
    return m;
}

void arm(NoticesPlugin& node, NoticesPluginState& s) {
    if (s.held.empty()) return;
    const auto next = std::min_element(s.held.begin(), s.held.end(), [](const Held& a, const Held& b) { return a.until < b.until; })->until;
    if (s.armed && *s.armed <= next) return;
    s.armed = next;
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(next - Clock::now()).count();
    rt::process_timers().send_after(uint32_t(std::max<long long>(1, ms + 1)), node, "expire");
}

void tell(NoticesPlugin& node, NoticesPluginState& s) {
    ++s.revision;
    node.broadcast_events_notices_state(whole(s));
    arm(node, s);
}

NoticesAnswer answer(PluginReason reason, const NoticesPluginState& s) {
    NoticesAnswer m{};
    m.reason = reason;
    m.has_state = true;
    m.state = whole(s);
    return m;
}

// Purged first; told when that changed anything, whatever comes of the request.
template <class Act> NoticesAnswer change(NoticesPlugin& node, NoticesPluginState& s, Act act) {
    const bool gone = purge(s);
    const auto reason = act();
    if (gone || reason == PLUGIN_OK) tell(node, s);
    return answer(reason, s);
}

}  // namespace

void NoticesPlugin::init(NoticesPluginState& s) {
    s.start = ivx::plugin::newStart();
    pg_watch<NoticesState>([this] { rt::post_info(*this, "listeners"); });
    s.attach = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Core, ivx::plugin::Identity{tipc_instance(), "notices", s.start, "0.1.0", ""});
}

void NoticesPlugin::handle_info(const char* info, NoticesPluginState& s) {
    const std::string_view what = info;
    if (what == "listeners") broadcast_events_notices_state(whole(s));
    if (what != "expire") return;
    s.armed.reset();
    if (purge(s)) tell(*this, s);
    else arm(*this, s);
}

NoticesState NoticesPlugin::handle_call(const NoticesNow&, NoticesPluginState& s) {
    if (purge(s)) tell(*this, s);
    return whole(s);
}

NoticePresent NoticesPlugin::handle_call(const NoticeNext&, NoticesPluginState& s) {
    if (purge(s)) tell(*this, s);  // checked again now, however long the presenter waited
    NoticePresent m{};
    const auto now = current(s);
    m.reason = now.empty() ? PLUGIN_NO_SUCH : PLUGIN_OK;
    if (!now.empty()) {
        m.has_notice = true;
        m.notice = now.front()->notice;
    }
    return m;
}

NoticesAnswer NoticesPlugin::handle_call(const NoticePublish& m, NoticesPluginState& s) {
    return change(*this, s, [&] {
        if (!m.has_notice || !valid(m.notice)) return PLUGIN_INVALID;
        const auto& n = m.notice;
        // A notice of that id, or the producer's of that key: the newer replaces it. Another producer's id is not its.
        const auto old = std::find_if(s.held.begin(), s.held.end(), [&](const Held& h) {
            return same(h.notice.id, n.id) || (same(h.notice.producer, n.producer) && same(h.notice.key, n.key));
        });
        if (old != s.held.end() && !same(old->notice.producer, n.producer)) return PLUGIN_REFUSED;
        if (old == s.held.end() && s.held.size() >= Most) return PLUGIN_REFUSED;
        const Held now{n, Clock::now() + std::chrono::milliseconds(n.lasts_ms), ++s.order};
        if (old != s.held.end()) *old = now;
        else s.held.push_back(now);
        return PLUGIN_OK;
    });
}

NoticesAnswer NoticesPlugin::handle_call(const NoticeDismiss& m, NoticesPluginState& s) {
    return change(*this, s, [&] {
        // Of this profile and not expired: what may be presented, and nothing else, is dismissed; once.
        const auto one = std::find_if(s.held.begin(), s.held.end(), [&](const Held& h) { return same(h.notice.id, m.id) && same(h.notice.profile, s.profile.c_str()); });
        if (!given(m.id) || one == s.held.end()) return PLUGIN_NO_SUCH;
        s.held.erase(one);
        return PLUGIN_OK;
    });
}

NoticesAnswer NoticesPlugin::handle_call(const NoticeWithdraw& m, NoticesPluginState& s) {
    return change(*this, s, [&] {
        const auto before = s.held.size();
        drop(s.held, [&](const Held& h) { return same(h.notice.producer, m.producer) && same(h.notice.key, m.key); });
        return s.held.size() == before ? PLUGIN_NO_SUCH : PLUGIN_OK;
    });
}

NoticesAnswer NoticesPlugin::handle_call(const NoticeProfile& m, NoticesPluginState& s) {
    if (given(m.profile) && same(m.profile, s.profile.c_str())) {  // so it is already: nothing changes, nothing is told
        if (purge(s)) tell(*this, s);
        return answer(PLUGIN_OK, s);
    }
    return change(*this, s, [&] {
        if (!given(m.profile)) return PLUGIN_INVALID;
        // What was private to the one before is gone; what is another's stays, and is not shown.
        drop(s.held, [&](const Held& h) {
            return same(h.notice.profile, s.profile.c_str()) && h.notice.sensitivity == system_notices_NoticeSensitivity_NoticeSensitivity_NOTICE_PRIVATE;
        });
        s.profile = m.profile;
        return PLUGIN_OK;
    });
}

}  // namespace system_notices
