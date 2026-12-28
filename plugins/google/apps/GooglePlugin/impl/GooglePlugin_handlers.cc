// The account's process: messages in, messages out. What is asked and when is //account.
#include "lib/GooglePlugin.hh"

#include "TimerService.hh"
#include "lib/ivx_plugin_codecs.hh"

#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iterator>
#include <string_view>

namespace system_google {
namespace {

namespace rt = ::theia::runtime;
namespace g = ivx::google;
using namespace system_ivx_plugin;

int64_t running() {  // s; a car's date may jump, this does not
    using namespace std::chrono;
    return duration_cast<seconds>(steady_clock::now().time_since_epoch()).count();
}

template <size_t N> void put(char (&to)[N], const std::string& from) {
    const auto s = g::cut(from, N - 1);
    to[s.copy(to, N - 1)] = '\0';
}

GooglePhase wire(g::Phase p) {
    switch (p) {
    case g::Phase::NoSignIn: return GOOGLE_NO_SIGN_IN;
    case g::Phase::Off: return GOOGLE_OFF;
    case g::Phase::NotGranted: return GOOGLE_NOT_GRANTED;
    case g::Phase::Asking: return GOOGLE_ASKING;
    case g::Phase::Well: return GOOGLE_WELL;
    case g::Phase::Unreachable: return GOOGLE_UNREACHABLE;
    case g::Phase::Refused: return GOOGLE_REFUSED;
    case g::Phase::Ended: return GOOGLE_ENDED;
    }
    return GOOGLE_PHASE_UNKNOWN;
}

PluginLink link(g::Phase p) {
    switch (p) {
    case g::Phase::NoSignIn: case g::Phase::Off: case g::Phase::NotGranted: return PLUGIN_LINK_UNSET;
    case g::Phase::Asking: return PLUGIN_LINK_UNKNOWN;
    case g::Phase::Well: return PLUGIN_LINK_WELL;
    case g::Phase::Unreachable: return PLUGIN_LINK_UNREACHABLE;
    case g::Phase::Refused: case g::Phase::Ended: return PLUGIN_LINK_REFUSED;
    }
    return PLUGIN_LINK_UNKNOWN;
}

template <class M> void stamp(M& m, const GooglePluginState& s) {
    m.has_stamp = true;
    put(m.stamp.start, s.start);
    m.stamp.revision = s.revision;
    m.stamp.link = link(s.account.phase());
}

GoogleState whole(const GooglePluginState& s) {
    GoogleState m{};
    stamp(m, s);
    m.phase = wire(s.account.phase());
    const auto one = [&](auto& to, g::Service of, size_t count) {
        to.phase = wire(s.account.phase(of));
        to.count = uint32_t(count);
        if (const auto age = s.account.age(of, running())) to.minutes_ago[to.minutes_ago_count++] = uint32_t(*age / 60);
    };
    m.has_calendar = m.has_tasks = true;
    one(m.calendar, g::Service::Calendar, s.account.events().size());
    one(m.tasks, g::Service::Tasks, s.account.tasks().size());
    return m;
}

std::string read(const std::string& file) {
    std::ifstream in(file);
    return {std::istreambuf_iterator<char>(in), {}};
}

// Nina's setup writes the file anew for another sign-in, or takes it away.
void look(GooglePluginState& s) {
    errno = 0;
    std::ifstream in(s.file);
    const bool unreadable = !in && errno != ENOENT;
    if (unreadable && !s.unreadable) rt::process_logger().warn("the sign-in is there and cannot be read");
    s.unreadable = unreadable;
    s.account.signIn(g::grant({std::istreambuf_iterator<char>(in), {}}), running());
    const auto choice = read(s.file.substr(0, s.file.rfind(".json")) + "-services.json");
    s.account.use(g::Service::Calendar, g::chosen(choice, "calendar"), running());
    s.account.use(g::Service::Tasks, g::chosen(choice, "tasks"), running());
}

// Two states that say the same are one; the minutes alone are no news. Each reading is: the words may be others.
std::string words(const GoogleState& m) {
    return std::to_string(m.phase) + '|' + std::to_string(m.calendar.phase) + '|' + std::to_string(m.tasks.phase);
}

// With a test's own server Google's names are the first part of its paths.
std::string to(const GooglePluginState& s, const std::string& url) {
    return s.from.empty() ? url : s.from + "/" + url.substr(url.find("://") + 3);
}

}  // namespace

void GooglePlugin::init(GooglePluginState& s) {
    s.start = ivx::plugin::newStart();
    const char *file = std::getenv("IVX_GOOGLE_SIGN_IN"), *home = std::getenv("HOME"), *from = std::getenv("IVX_GOOGLE_FROM");
    s.file = file ? file : std::string(home ? home : "") + "/.config/nina/google-token.json";
    s.from = from ? from : "";
    std::vector<std::string> hosts{"oauth2.googleapis.com", "www.googleapis.com", "tasks.googleapis.com"};
    if (from) {
        rt::process_logger().warn("STAND-IN: Google is a test's own server");
        hosts = {s.from.substr(s.from.find("://") + 3)};
    }
    s.get = std::make_unique<ivx::net::Get>("ivx-google/0.1", hosts, from ? "http" : "https");
    look(s);
    s.told = words(whole(s));
    pg_watch<GoogleState>([this] { rt::post_info(*this, "listeners"); });
    s.attach = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Core, ivx::plugin::Identity{tipc_instance(), "google", s.start, "0.2.2", ""});
    if (!s.net.watching()) rt::process_logger().warn(s.net.why());  // once a start: it asks again by time only
    rt::post_info(*this, "tick");
}

static void tell(GooglePlugin& node, GooglePluginState& s, bool read) {
    auto m = whole(s);
    auto said = words(m);
    if (said == s.told && !read) return;
    s.told = std::move(said);
    m.stamp.revision = ++s.revision;
    node.broadcast_events_google_state(m);
}

// What went wrong, once for each change: Google that is not reached is asked again within seconds, and the log says it
// when it starts, when its words change, and when Google answers again.
static void said(GooglePluginState& s, const std::string& problem) {
    if (const auto why = s.account.why(); !why.empty()) {
        const std::string now = why + (problem.empty() ? "" : ": " + problem);
        if (now != s.logged) rt::process_logger().warn(now);
        s.logged = now;
    } else if (!s.logged.empty() && s.account.phase() != g::Phase::Unreachable && s.account.phase() != g::Phase::Refused) {
        rt::process_logger().info("Google answers again");
        s.logged.clear();
    }
}

static void ask(GooglePlugin& node, GooglePluginState& s) {
    auto r = s.account.due(running(), std::time(nullptr));
    if (!r) return;
    const auto done = [&node, &s, number = r->number](ivx::net::Answer a) {
        {
            const std::lock_guard lock(s.mutex);
            s.came.emplace_back(number, std::move(a));
        }
        rt::post_info(node, "came");
    };
    if (r->post) s.get->post(to(s, r->url), r->headers, std::move(r->body), done);
    else s.get->ask(to(s, r->url), r->headers, done);
}

void GooglePlugin::handle_info(const char* info, GooglePluginState& s) {
    const std::string_view what = info;
    if (what == "tick") {
        if (s.net.changed()) s.account.netChanged(running());
        look(s);
        ask(*this, s);
        tell(*this, s, false);
        rt::process_timers().send_after(1000, *this, "tick");
    } else if (what == "came") {
        std::deque<std::pair<uint64_t, ivx::net::Answer>> came;
        {
            const std::lock_guard lock(s.mutex);
            came.swap(s.came);
        }
        const auto age = [&](g::Service of) { return s.account.age(of, running()).value_or(-1); };
        bool read = false;
        for (auto& [number, a] : came) {
            const auto calendar = age(g::Service::Calendar), tasks = age(g::Service::Tasks);
            s.account.take(number, a.what == ivx::net::Answer::Answered ? g::Answer{int(a.status), std::move(a.body)} : g::Answer{}, running());
            read |= age(g::Service::Calendar) != calendar || age(g::Service::Tasks) != tasks;
            said(s, a.problem);
        }
        ask(*this, s);
        tell(*this, s, read);
    } else if (what == "listeners") {
        broadcast_events_google_state(whole(s));
    }
}

GoogleState GooglePlugin::handle_call(const GoogleNow&, GooglePluginState& s) { return whole(s); }

GoogleState GooglePlugin::handle_call(const GoogleAgain&, GooglePluginState& s) {
    s.account.again(running());
    ask(*this, s);
    return whole(s);
}

GoogleEvents GooglePlugin::handle_call(const GoogleEventsGet& q, GooglePluginState& s) {
    GoogleEvents m{};
    stamp(m, s);
    m.phase = wire(s.account.phase(g::Service::Calendar));
    const auto& all = s.account.events();
    m.all = uint32_t(all.size());
    for (size_t i = q.from; i < all.size() && m.events_count < std::size(m.events); ++i) {
        auto& e = m.events[m.events_count++];
        e.start = uint64_t(all[i].start);
        e.end = uint64_t(all[i].end);
        e.all_day = all[i].allDay;
        put(e.title, all[i].title);
        put(e.where, all[i].where);
    }
    return m;
}

GoogleTasks GooglePlugin::handle_call(const GoogleTasksGet& q, GooglePluginState& s) {
    GoogleTasks m{};
    stamp(m, s);
    m.phase = wire(s.account.phase(g::Service::Tasks));
    for (const auto& l : s.account.lists())
        if (l.id == s.account.list()) put(m.list, l.title);
    const auto& all = s.account.tasks();
    m.all = uint32_t(all.size());
    for (size_t i = q.from; i < all.size() && m.tasks_count < std::size(m.tasks); ++i) {
        auto& t = m.tasks[m.tasks_count++];
        put(t.title, all[i].title);
        put(t.due, all[i].due);
        t.under = all[i].under;
    }
    return m;
}

}  // namespace system_google
