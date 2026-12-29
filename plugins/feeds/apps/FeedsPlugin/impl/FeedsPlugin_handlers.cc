// The process: messages in, messages out. No handler waits for the network.
#include "lib/FeedsPlugin.hh"

#include "TimerService.hh"
#include "lib/ivx_plugin_codecs.hh"
#include "model.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iterator>
#include <string_view>

namespace system_feeds {
namespace {

namespace rt = ::theia::runtime;
using namespace ivx::feeds;

constexpr size_t PageOfOne = 4;  // stories of one publisher on the view's page

int64_t steady() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}
int64_t wall() {
    using namespace std::chrono;
    return duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
}

template <size_t N> void put(char (&to)[N], const std::string& from) {
    size_t n = std::min(from.size(), N - 1);
    while (n && n < from.size() && (from[n] & 0xC0) == 0x80) --n;  // never half a character
    to[from.copy(to, n)] = '\0';
}

FeedsPhase wire(Phase p) {
    switch (p) {
    case Phase::Loading: return FEEDS_LOADING;
    case Phase::Ready: return FEEDS_READY;
    case Phase::Offline: return FEEDS_OFFLINE;
    case Phase::NoneOn: return FEEDS_NONE_ON;
    }
    return FEEDS_PHASE_UNKNOWN;
}

FeedsReading wire(const Source& s) {
    if (!s.on) return FEEDS_SWITCHED_OFF;
    if (!s.tried) return FEEDS_READING_UNKNOWN;
    switch (s.last) {
    case Fetched::New:
    case Fetched::NotChanged: return FEEDS_READ;
    case Fetched::Unreachable: return FEEDS_NOT_REACHED;
    case Fetched::Refused: return FEEDS_REFUSED;
    case Fetched::NotAFeed: return FEEDS_NOT_UNDERSTOOD;
    }
    return FEEDS_READING_UNKNOWN;
}

// None is "not known": a 0 would be read as "just now".
template <class M> void ago(M& m, int64_t minutes) {
    if (minutes < 0) return;
    m.minutes_ago[0] = uint32_t(minutes);
    m.minutes_ago_count = 1;
}

// The publishers as one service, for every plugin's stamp.
system_ivx_plugin::PluginLink serviceOf(Phase p) {
    using namespace system_ivx_plugin;
    switch (p) {
    case Phase::Loading: return PLUGIN_LINK_UNKNOWN;
    case Phase::Ready: return PLUGIN_LINK_WELL;
    case Phase::Offline: return PLUGIN_LINK_UNREACHABLE;
    case Phase::NoneOn: return PLUGIN_LINK_UNKNOWN;  // not UNSET, "never set up": the person switched them off, and the phase says so
    }
    return PLUGIN_LINK_UNKNOWN;
}

template <class M> void stamp(M& m, const FeedsPluginState& s) {
    m.has_stamp = true;
    put(m.stamp.start, s.start);
    m.stamp.revision = s.news->revision();
    m.stamp.link = serviceOf(s.news->phase());  // `active` never: nothing of the news goes on
}

FeedsSettingsNow set(const FeedsPluginState& s) {
    FeedsSettingsNow m{};
    stamp(m, s);
    s.settings->tell(m);
    return m;
}

// By their ids, whatever the order of the list.
std::vector<bool> chosen(const FeedsPluginState& s) {
    std::vector<bool> on(s.news->list().size(), true);
    ivx::plugin::SettingsOf<FeedsSettings>::each(s.settings->now(), [&](const char* key, const bool& value, const auto&) {
        for (size_t i = 0; i < on.size(); ++i)
            if (s.news->list()[i].id == key) on[i] = value;
    });
    return on;
}

template <class M> void head(M& m, const FeedsPluginState& s) {
    stamp(m, s);
    m.phase = wire(s.news->phase());
    for (size_t i = 0; i < s.news->list().size() && m.publishers_count < std::size(m.publishers); ++i) {
        auto& to = m.publishers[m.publishers_count++];
        const Source& from = s.news->source(i);
        put(to.name, s.news->list()[i].name);
        to.reading = wire(from);
        ago(to, from.read ? std::max<int64_t>(0, (wall() - from.read) / 60) : -1);
    }
}

template <class M> void stories(M& m, const std::vector<Item>& from, const News& news) {
    for (const Item& i : from) {
        if (m.stories_count == std::size(m.stories)) break;
        auto& to = m.stories[m.stories_count++];
        put(to.publisher, news.list()[i.publisher].name);
        put(to.title, i.story.title);
        put(to.summary, i.story.summary);
        ago(to, news.minutes(i.story));
    }
}

Asked asked(size_t top, size_t each) {
    Asked a;
    a.top = top;
    a.each = each;
    return a;
}

FeedsPage page(const FeedsPluginState& s) {
    FeedsPage m{};
    head(m, s);
    stories(m, *s.news->stories(asked(std::size(m.stories), PageOfOne)), *s.news);
    return m;
}

}  // namespace

void FeedsPlugin::init(FeedsPluginState& s) {
    s.start = ivx::plugin::newStart();
    s.settings = std::make_unique<ivx::plugin::Settings<FeedsSettings>>("feeds");
    for (const auto& line : s.settings->said()) rt::process_logger().warn(line);
    // For tests: their own server in place of the publishers', "http://127.0.0.1:PORT".
    std::vector<Publisher> list = publishers();
    const char* stand_in = std::getenv("IVX_FEEDS_FROM");
    if (stand_in)
        for (auto& p : list) p.url = std::string(stand_in) + "/" + p.id;
    s.news = std::make_unique<News>(
        steady, wall, [&s](size_t i, bool anew) { s.fetch->get(i, anew); }, [this, &s] {
            broadcast_events_feeds_page(page(s));
            if (s.nina) s.nina->changed(s.news->revision());
        }, list);
    s.fetch = std::make_unique<Fetch>(
        list,
        [this, &s](size_t i, Fetched f) {
            {
                const std::lock_guard lock(s.mutex);
                s.came.emplace_back(i, std::move(f));
            }
            rt::post_info(*this, "came");
        },
        stand_in ? "http" : "https");
    s.news->choose(chosen(s));
    // Whoever begins to listen is told what is: a change while it joined was told to nobody.
    pg_watch<FeedsPage>([this] { rt::post_info(*this, "listeners"); });
    const ivx::plugin::Identity me{tipc_instance(), "feeds", s.start, "0.2.1", ivx::plugin::Model};
    s.core = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Core, me);
    s.nina = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Nina, me);
    if (!s.net.watching()) rt::process_logger().warn(s.net.why());  // once a start: it asks again by time only
    rt::post_info(*this, "tick");
}

void FeedsPlugin::handle_info(const char* info, FeedsPluginState& s) {
    const std::string_view what = info;
    if (what == "tick") {
        if (s.net.changed()) s.news->netChanged();
        s.news->tick();
        rt::process_timers().send_after(1000, *this, "tick");
    } else if (what == "came") {
        std::pair<size_t, Fetched> one;
        {
            const std::lock_guard lock(s.mutex);
            if (s.came.empty()) return;
            one = std::move(s.came.front());
            s.came.pop_front();
        }
        // Once for each change of a publisher: one that is not reached is asked again within seconds.
        if (s.logged.size() < s.news->list().size()) s.logged.resize(s.news->list().size());
        if (auto& was = s.logged[one.first]; one.second.problem != was) {
            const auto& name = s.news->list()[one.first].name;
            if (one.second.problem.empty())
                rt::process_logger().info(name + " is read again");
            else
                rt::process_logger().warn(name + " was not read: " + one.second.problem);
            was = one.second.problem;
        }
        s.news->got(one.first, std::move(one.second));
    } else if (what == "listeners") {
        broadcast_events_feeds_page(page(s));
    }
}

FeedsState FeedsPlugin::handle_call(const FeedsNow&, FeedsPluginState& s) {
    FeedsState m{};
    head(m, s);
    m.stories = uint32_t(s.news->stories(asked(1000, 0))->size());
    return m;
}

FeedsPage FeedsPlugin::handle_call(const FeedsShow&, FeedsPluginState& s) { return page(s); }

FeedsStories FeedsPlugin::handle_call(const FeedsNews& m, FeedsPluginState& s) {
    FeedsStories out{};
    Asked a = asked(m.top ? std::min<size_t>(m.top, std::size(out.stories)) : 5, m.words[0] ? 0 : 2);
    a.publisher = m.publisher;
    a.words = m.words;
    out.phase = wire(s.news->phase());
    const auto found = s.news->stories(a);
    out.reason = found ? system_ivx_plugin::PLUGIN_OK : system_ivx_plugin::PLUGIN_NO_SUCH;
    if (found) stories(out, *found, *s.news);
    // Read well the last time, or its stories are still here: whom she may offer.
    for (size_t i = 0; i < s.news->list().size() && out.can_be_read_count < std::size(out.can_be_read); ++i) {
        const auto& name = s.news->list()[i].name;
        Asked of = asked(1, 0);
        of.publisher = name;
        const auto held = s.news->stories(of);
        if (wire(s.news->source(i)) == FEEDS_READ || (held && !held->empty())) put(out.can_be_read[out.can_be_read_count++], name);
    }
    return out;
}

FeedsSettingsNow FeedsPlugin::handle_call(const FeedsSettingsGet&, FeedsPluginState& s) { return set(s); }

FeedsSettingsAnswer FeedsPlugin::handle_call(const FeedsSettingsSet& m, FeedsPluginState& s) {
    using Set = ivx::plugin::Settings<FeedsSettings>::Set;
    FeedsSettingsAnswer out{};
    const auto done = m.has_settings ? s.settings->set(m.settings) : Set::Wrong;  // nothing said is not "all off"
    out.reason = done == Set::Done ? system_ivx_plugin::PLUGIN_OK : done == Set::Wrong ? system_ivx_plugin::PLUGIN_INVALID : system_ivx_plugin::PLUGIN_REFUSED;
    put(out.wrong, s.settings->wrong());
    if (done == Set::Done) s.news->choose(chosen(s));  // tells every panel, and Nina
    out.has_now = true;
    out.now = set(s);
    return out;
}

}  // namespace system_feeds
