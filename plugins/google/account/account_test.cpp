#include "Account.h"

#include "Backoff.h"

#include <cstdio>

using namespace ivx::google;
namespace {
int failed = 0;
#define CHECK(x) ((x) ? void() : (void)(++failed, std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x)))

constexpr int64_t Wall = 1798274400;  // 26 December 2026
const Answer Access{200, R"({"access_token":"AT","expires_in":3600})"};
const Answer Events{200, R"({"items":[{"summary":"Dinner","start":{"dateTime":"2026-12-26T19:00:00Z"},"end":{"dateTime":"2026-12-26T20:00:00Z"}}]})"};
const Answer Lists{200, R"({"items":[{"id":"l/1","title":"Home"},{"id":"l2","title":"Work"}]})"};
const Answer Tasks{200, R"({"items":[{"id":"t","title":"Water the plants","position":"1"}]})"};

Grant aGrant() { return {"client", "se cret", "re/fresh", {"https://www.googleapis.com/auth/calendar", "https://www.googleapis.com/auth/tasks"}, "project"}; }
bool has(const std::optional<Request>& r, const std::string& what) { return r && r->url.find(what) != std::string::npos; }

struct Rig {
    Account a;
    int64_t now = 1000;
    Rig(Grant g = aGrant()) { a.signIn(g, now); }
    std::optional<Request> due() { return a.due(now, Wall); }
    // What is asked next is this, and it is answered so.
    bool step(const std::string& url, const Answer& answer) {
        const auto r = due();
        if (!has(r, url)) return std::printf("asked %s\n", r ? r->url.c_str() : "nothing"), false;
        a.take(r->number, answer, now);
        return true;
    }
    bool whole() { return step("/token", Access) && step("/events", Events) && step("/lists?", Lists) && step("/tasks?", Tasks) && !due(); }
};

void itReads() {
    Rig r;
    CHECK(r.a.phase() == Phase::Asking);
    const auto t = r.due();
    CHECK(t && t->post && t->url == "https://oauth2.googleapis.com/token" && t->body == "grant_type=refresh_token&client_id=client&refresh_token=re%2Ffresh&client_secret=se%20cret");
    CHECK(!r.due());  // one at a time
    r.a.take(t->number, Access, r.now);
    const auto e = r.due();
    CHECK(has(e, "https://www.googleapis.com/calendar/v3/calendars/primary/events?") && !e->post && e->headers.at("authorization") == "Bearer AT" && e->headers.at("x-goog-user-project") == "project");
    CHECK(e && e->url.find("re%2Ffresh") == e->url.npos && e->url.find("AT") == e->url.npos);
    r.a.take(e->number, Events, r.now);
    CHECK(r.a.phase(Service::Calendar) == Phase::Well && r.a.phase() == Phase::Asking && r.a.events().size() == 1);
    CHECK(r.step("tasks.googleapis.com/tasks/v1/users/@me/lists?", Lists) && r.step("/lists/l%2F1/tasks?", Tasks) && !r.due());
    CHECK(r.a.phase() == Phase::Well && r.a.tasks().size() == 1 && r.a.list() == "l/1" && r.a.why().empty());
    r.now += Account::kEvery - 1;
    CHECK(!r.due() && r.a.age(Service::Calendar, r.now) == Account::kEvery - 1);
    r.now += 1;
    CHECK(r.step("/events", Events));  // the access token is good for an hour
    r.now += 3600;
    CHECK(r.whole());
}

void noNetwork() {
    Rig r;
    CHECK(r.whole());
    r.now += 3600;
    CHECK(r.step("/token", {}) && !r.due() && r.a.phase() == Phase::Unreachable && r.a.why() == "google's token end: no answer" && r.a.why().empty());
    CHECK(r.a.events().size() == 1 && r.a.tasks().size() == 1);  // they stay
    int64_t waited = 0;
    for (const int64_t wait : {1, 2, 4, 8, 16, 32, 60}) {  // no answer: 1 s doubling to a minute (common/net/Backoff.h)
        r.now += wait - 1;
        CHECK(!r.due());
        r.now += 1;
        waited += wait;
        CHECK(r.step("/token", {}));
    }
    r.a.again(r.now);  // the person
    CHECK(r.whole() && r.a.phase() == Phase::Well);
    // No answer at all, not even that there is none.
    r.now += Account::kEvery;
    CHECK(has(r.due(), "/events"));
    r.now += Account::kTimeout;
    CHECK(!r.due() && r.a.phase() == Phase::Unreachable);
}

// The network changes: what was not reached is asked at once; what Google refused is not.
void aChangeOfTheNetwork() {
    Rig r;
    CHECK(r.whole());
    r.now += 3600;
    CHECK(r.step("/token", {}) && !r.due() && r.a.phase() == Phase::Unreachable);
    r.a.netChanged(r.now);
    CHECK(r.whole());
    r.now += 3600;
    CHECK(r.step("/token", {503, ""}) && r.a.phase() == Phase::Refused);
    r.a.netChanged(r.now);
    CHECK(!r.due());  // Google answered: its own wait, 15 s
    r.now += Account::kSoon;
    CHECK(has(r.due(), "/token"));
}

void theSignInEnds() {
    Rig r;
    CHECK(r.whole());
    r.now += 3600;
    CHECK(r.step("/token", {400, R"({"error":"invalid_grant","error_description":"Token of a@example.org"})"}));
    CHECK(r.a.phase() == Phase::Ended && r.a.why() == "google's token end: invalid_grant");
    r.now += 9 * 3600;
    CHECK(!r.due());
    r.a.signIn(aGrant(), r.now);  // the same file
    CHECK(!r.due());
    r.a.again(r.now);
    CHECK(has(r.due(), "/token"));
    auto g = aGrant();
    g.refresh = "another";
    r.a.signIn(g, r.now);
    CHECK(r.a.events().empty() && r.a.tasks().empty() && r.a.phase() == Phase::Asking);  // maybe another person's
    CHECK(has(r.due(), "/token"));
    r.a.signIn({}, r.now);
    CHECK(r.a.phase() == Phase::NoSignIn && !r.due());
}

void refusals() {
    Rig r;
    const auto t = r.due();
    r.a.take(t->number, {200, R"({"access_token":"A\r\nx: y","expires_in":3600})"}, r.now);
    CHECK(r.a.phase() == Phase::Refused && !r.due());
    r.a.again(r.now);
    CHECK(r.step("/token", {200, R"({"access_token":"AT","expires_in":30})"}) && !r.due());  // not again and again
    r.a.again(r.now);
    CHECK(r.step("/token", Access));
    // The person's project may not carry it: the same again without.
    const Answer no{403, R"({"error":{"code":403,"message":"about a@example.org","status":"PERMISSION_DENIED"}})"};
    CHECK(r.step("/events", no));
    const auto bare = r.due();
    CHECK(has(bare, "/events") && !bare->headers.count("x-goog-user-project"));
    r.a.take(bare->number, no, r.now);
    CHECK(r.a.phase(Service::Calendar) == Phase::Refused && r.a.why() == "google's calendar: 403 PERMISSION_DENIED");
    CHECK(r.step("/lists?", Lists) && r.step("/tasks?", Tasks) && !r.due());  // the tasks go on
    CHECK(r.a.phase(Service::Tasks) == Phase::Well && r.a.phase() == Phase::Refused);
    r.now += 15;
    CHECK(r.due()->headers.count("x-goog-user-project") && !r.due());
    // An access token that is not taken: another one, after the wait.
    Rig u;
    CHECK(u.step("/token", Access) && u.step("/events", {401, ""}) && u.step("/token", Access) && u.step("/lists?", {200, "<html>"}) && !u.due());
    CHECK(u.a.why() == "google's tasks: 200 not_understood");
}

void whatThePersonUses() {
    Rig r;
    CHECK(r.whole());
    r.a.use(Service::Calendar, false, r.now);
    CHECK(r.a.events().empty() && r.a.phase(Service::Calendar) == Phase::Off && r.a.phase() == Phase::Well);
    r.a.use(Service::Tasks, false, r.now);
    r.now += Account::kEvery;
    CHECK(!r.due() && r.a.phase() == Phase::Off);
    r.a.use(Service::Calendar, true, r.now);
    const auto e = r.due();
    CHECK(has(e, "/events"));
    r.a.use(Service::Calendar, false, r.now);  // while it is asked
    r.a.take(e->number, Events, r.now);
    r.a.take(e->number, Tasks, r.now);
    CHECK(r.a.events().empty() && r.a.tasks().empty());  // nobody's any more, whatever it says

    auto g = aGrant();
    g.scopes = {"https://www.googleapis.com/auth/tasks.readonly"};
    Rig n(g);
    CHECK(n.a.phase(Service::Calendar) == Phase::NotGranted && n.a.phase() == Phase::Asking);
    CHECK(n.step("/token", Access) && n.step("/lists?", Lists) && n.step("/tasks?", Tasks) && !n.due());
}

void anotherList() {
    Rig r;
    CHECK(r.whole());
    r.a.choose("l2", r.now);
    CHECK(r.step("/lists?", Lists) && r.a.tasks().empty() && r.step("/lists/l2/tasks?", Tasks) && !r.due() && r.a.list() == "l2");
    r.a.choose("l2", r.now);
    CHECK(!r.due());
    r.a.choose("gone", r.now);
    CHECK(r.step("/lists?", Lists) && r.step("/lists/l%2F1/tasks?", Tasks));
    r.now += Account::kEvery;
    CHECK(r.step("/events", Events) && r.step("/lists?", {200, "{}"}) && !r.due() && r.a.tasks().empty() && r.a.phase() == Phase::Well);
}
}  // namespace

// Google's log line (why) never holds a token, a code or the account's address, wherever Google's answer puts them
// (revisor, bugs.md #14): only its documented error words, an HTTP status, our own words.
void itsLogHoldsNoTokenCodeOrAddress() {
    const char* const secrets[] = {"ya29", "AbC", "4/0AQ", "Ed8x", "example", "person"};
    const auto clean = [&](const std::string& why) {
        for (const char* s : secrets)
            if (why.find(s) != why.npos) return std::printf("in the log: %s\n", why.c_str()), false;
        return !why.empty();
    };
    Rig r;
    CHECK(r.step("/token", {400, R"({"error":"ya29.a0AbC-123 person@example.org","error_description":"4/0AQlEd8x"})"}));
    const auto w = r.a.why();  // the log's line, once
    CHECK(clean(w) && w == "google's token end: 400 unlisted");
    Rig s;
    CHECK(s.whole());
    s.now += 3600;
    CHECK(s.step("/token", Access));
    const Answer odd{403, R"({"error":{"code":403,"status":"person@example.org 4/0AQlEd8x","message":"ya29.a0AbC"}})"};
    CHECK(s.step("/events", odd) && s.step("/events", odd));  // asked again without the project, as Google's refusals are
    const auto v = s.a.why();
    CHECK(clean(v) && v == "google's calendar: 403 unlisted");
}

int main() {
    ivx::net::retryJitter = [] { return 1.0; };
    itReads(), noNetwork(), aChangeOfTheNetwork(), theSignInEnds(), refusals(), whatThePersonUses(), anotherList(), itsLogHoldsNoTokenCodeOrAddress();
    std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
