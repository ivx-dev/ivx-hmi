// The notices' process (plugins/notices), asked as a presenter (L8) and producers would: notices_test PROCESS CONFIG
//
// INF-T15 (IVX-INF 4.6, its table): "Defer a notice past expiry and dismiss a current ringing notice twice | Zero expired
// presentations, one effective dismissal, zero call control operations." And of 4.6: "Publish notices with trusted
// producer, notice ID, deduplication key, profile, expiry, sensitivity and permitted action references. L8 can defer or
// suppress presentation. Recheck validity before display. `dismiss(noticeId)` removes the eligible notice once.
// Dismissing a ring notice cannot reject a call."
#include "NodeRef.hh"
#include "TipcMux.hh"
#include "lib/NoticesPlugin.hh"
#include "lib/ivx_plugin_codecs.hh"

#include <linux/tipc.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

namespace rt = ::theia::runtime;
using namespace system_notices;
using namespace system_ivx_plugin;
using Notice = system_notices_Notice;

static int process = 0;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); if (process > 0) kill(process, SIGKILL); std::_Exit(1); } } while (false)

struct Notices { static constexpr const char* kNodeName = "notices_plugin"; };
template <class Answer, class Request> static Answer ask(const Request& m) {
    rt::RemoteRef<Notices, 0xD0495301u, 19u> notices;
    for (int i = 0; i < 50 && !notices.connect(100); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    const auto r = rt::call<Answer>(notices, m, 0, 1000);
    CHECK(r.tag == rt::CallTag::Reply);
    return r.reply;
}
template <size_t N> static void put(char (&to)[N], const std::string& from) { to[from.copy(to, N - 1)] = '\0'; }

static Notice notice(const char* id, const char* producer, const char* key, uint32_t ms, NoticeKind kind = system_notices_NoticeKind_NoticeKind_NOTICE_PLAIN,
                     NoticeLevel level = system_notices_NoticeLevel_NoticeLevel_NOTICE_INFO, const char* profile = "default",
                     NoticeSensitivity sensitivity = system_notices_NoticeSensitivity_NoticeSensitivity_NOTICE_PUBLIC) {
    Notice n{};
    put(n.id, id);
    put(n.producer, producer);
    put(n.key, key);
    put(n.profile, profile);
    put(n.title, std::string("Title of ") + id);
    put(n.words, std::string("Words of ") + id);
    n.lasts_ms = ms;
    n.kind = kind;
    n.level = level;
    n.sensitivity = sensitivity;
    return n;
}
static PluginReason publish(const Notice& n) {
    NoticePublish m{};
    m.has_notice = true;
    m.notice = n;
    return ask<NoticesAnswer>(m).reason;
}
static PluginReason dismiss(const char* id) {
    NoticeDismiss m{};
    put(m.id, id);
    return ask<NoticesAnswer>(m).reason;
}
static PluginReason profile(const char* name) {
    NoticeProfile m{};
    put(m.profile, name);
    return ask<NoticesAnswer>(m).reason;
}
static PluginReason withdraw(const char* producer, const char* key) {
    NoticeWithdraw m{};
    put(m.producer, producer);
    put(m.key, key);
    return ask<NoticesAnswer>(m).reason;
}
static NoticesState now() { return ask<NoticesState>(NoticesNow{}); }
static std::string ids() {  // what may be presented now, in its order, as "a b"
    const auto s = now();
    std::string out;
    for (size_t i = 0; i < s.notices_count; ++i) out += (i ? " " : "") + std::string(s.notices[i].id);
    return out;
}
static std::string next() {  // what the presenter would present now; "-": nothing
    const auto p = ask<NoticePresent>(NoticeNext{});
    return p.reason == PLUGIN_OK && p.has_notice ? p.notice.id : "-";
}

// A call control that counts what reaches it: the ring's own action names it, so that whatever acted on a notice's
// actions would act here.
constexpr uint32_t CallControl = 0xD04953FEu, Call = 7;
struct Phone {
    int socket = ::socket(AF_TIPC, SOCK_RDM | SOCK_NONBLOCK, 0);
    Phone() {
        sockaddr_tipc at{};
        at.family = AF_TIPC;
        at.addrtype = TIPC_SERVICE_ADDR;
        at.scope = TIPC_NODE_SCOPE;
        at.addr.name.name.type = CallControl;
        at.addr.name.name.instance = Call;
        CHECK(socket >= 0 && bind(socket, reinterpret_cast<sockaddr*>(&at), sizeof at) == 0);
    }
    int received() const {
        int n = 0;
        for (char b[1024]; recv(socket, b, sizeof b, 0) >= 0;) ++n;
        return n;
    }
};

int main(int, char** argv) {
    rt::TipcMux mux;
    rt::set_process_mux(&mux);
    mux.start();
    Phone phone;
    setenv("THEIA_CONFIG", argv[2], 1);
    process = fork();
    if (!process) {
        execl(argv[1], argv[1], nullptr);
        std::_Exit(127);
    }
    using std::chrono::milliseconds;
    using std::this_thread::sleep_for;
    const auto ok = PLUGIN_OK, none = PLUGIN_NO_SUCH;
    const auto refused = PLUGIN_REFUSED, invalid = PLUGIN_INVALID;
    const auto ring = system_notices_NoticeKind_NoticeKind_NOTICE_RING, plain = system_notices_NoticeKind_NoticeKind_NOTICE_PLAIN;
    const auto urgent = system_notices_NoticeLevel_NoticeLevel_NOTICE_URGENT, info = system_notices_NoticeLevel_NoticeLevel_NOTICE_INFO;
    const auto secret = system_notices_NoticeSensitivity_NoticeSensitivity_NOTICE_PRIVATE;

    CHECK(ids() == "" && next() == "-" && std::string(now().profile) == "default");

    // VAL-IT34 (its expired notice). INF-T15, its first half: the presenter defers it past its expiry; asked then, nothing; and the state has it no more.
    CHECK(publish(notice("soon", "test", "soon", 300)) == ok && ids() == "soon" && next() == "soon");
    sleep_for(milliseconds(600));  // deferred: driving, or another is shown
    CHECK(next() == "-" && ids() == "");
    CHECK(publish(notice("late", "test", "late", 300)) == ok);
    sleep_for(milliseconds(600));
    CHECK(dismiss("late") == none && ids() == "");  // nor is an expired one dismissed: it is not there
    std::puts("PASS INF-T15 deferred past its expiry: zero presentations of it, by the presenter's asking or in the state");

    // Its second half: a ring, current, dismissed twice: dismissed once, and nothing reaches the call's control.
    Notice call = notice("ring-7", "phone", "call 7", 30000, ring, urgent);
    put(call.actions[call.actions_count++], "tipc:0xd04953fe:7 reject");
    put(call.actions[call.actions_count++], "tipc:0xd04953fe:7 answer");
    CHECK(publish(call) == ok && next() == "ring-7");
    const auto before = now().stamp.revision;
    CHECK(dismiss("ring-7") == ok && dismiss("ring-7") == none);
    CHECK(ids() == "" && next() == "-" && now().stamp.revision == before + 1);
    sleep_for(milliseconds(200));
    CHECK(phone.received() == 0);
    std::puts("PASS INF-T15 a ringing notice dismissed twice: one effective dismissal, zero call control operations");

    // A producer's newer notice of one key replaces the older; another producer's id is not its; another's key is its own.
    CHECK(publish(notice("weather-1", "weather", "warning", 30000)) == ok && publish(notice("weather-2", "weather", "warning", 30000)) == ok);
    CHECK(ids() == "weather-2");
    CHECK(publish(notice("weather-2", "radio", "traffic", 30000)) == refused && ids() == "weather-2");
    CHECK(publish(notice("traffic-1", "radio", "warning", 30000)) == ok && ids() == "weather-2 traffic-1");
    std::puts("PASS NO-01 deduplicated by the producer's key: replaced, not added; another producer cannot take an id");

    // The most urgent first; withdrawn by its key, as her spoken notes are; once.
    CHECK(publish(notice("fuel", "car", "fuel", 30000, plain, urgent)) == ok && next() == "fuel" && ids() == "fuel weather-2 traffic-1");
    CHECK(withdraw("car", "fuel") == ok && withdraw("car", "fuel") == none && ids() == "weather-2 traffic-1");
    std::puts("PASS NO-02 the most urgent is presented first; a producer withdraws its notice by its key, once");

    // Another profile's are not shown; what was private to the one left is gone.
    CHECK(publish(notice("anna-1", "agenda", "next", 30000, plain, info, "anna")) == ok);
    CHECK(publish(notice("mine", "agenda", "mine", 30000, plain, info, "default", secret)) == ok);
    CHECK(ids() == "weather-2 traffic-1 mine");
    CHECK(dismiss("anna-1") == none);  // not of this profile: not dismissed from here
    CHECK(profile("anna") == ok && ids() == "anna-1" && next() == "anna-1");
    CHECK(profile("default") == ok && ids() == "weather-2 traffic-1");
    CHECK(profile("default") == ok);
    std::puts("PASS NO-03 of another profile nothing is shown or dismissed; a private notice is gone when its profile is left");

    const auto same = now();
    Notice n = notice("x", "test", "x", 30000);
    for (auto wrong : std::initializer_list<void (*)(Notice&)>{[](Notice& n) { n.lasts_ms = 0; }, [](Notice& n) { n.key[0] = '\0'; }, [](Notice& n) { n.producer[0] = '\0'; },
                       [](Notice& n) { n.profile[0] = '\0'; }, [](Notice& n) { n.lasts_ms = 25u * 3600 * 1000; },
                       [](Notice& n) { n.title[0] = n.words[0] = '\0'; }, [](Notice& n) { n.kind = NoticeKind(9); }}) {
        Notice bad = n;
        wrong(bad);
        CHECK(publish(bad) == invalid);
    }
    CHECK(profile("") == invalid && dismiss("") == none);
    CHECK(now().stamp.revision == same.stamp.revision && ids() == "weather-2 traffic-1");
    std::puts("PASS NO-04 a notice without its producer, key, profile, expiry or words is refused, and nothing changes");

    kill(process, SIGKILL);
    waitpid(process, nullptr, 0);
    std::fflush(stdout);
    return 0;
}
