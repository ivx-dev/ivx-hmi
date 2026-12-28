#include "Grant.h"
#include "Said.h"

#include <cstdio>
#include <cstdlib>
#include <ctime>

using namespace ivx::google;
namespace {
int failed = 0;
#define CHECK(x) ((x) ? void() : (void)(++failed, std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x)))

void aGrant() {
    const auto g = grant(R"({"client_id":"c","client_secret":"s","refresh_token":"r","scopes":["https://www.googleapis.com/auth/calendar.readonly"],"account":"a@example.org","quota_project":"p-1","granted":"x"})");
    CHECK(g && g->client == "c" && g->secret == "s" && g->refresh == "r" && g->project == "p-1");
    CHECK(g && g->allows("https://www.googleapis.com/auth/calendar") && !g->allows("https://www.googleapis.com/auth/tasks"));
    CHECK(grant(R"({"client_id":"c","refresh_token":"r"})")->allows("anything"));  // it does not say
    CHECK(grant(R"({"client_id":"c","refresh_token":"r","quota_project":"p\r\nx: y"})")->project.empty());
    for (const char* bad : {"", "[]", "{", "{}", R"({"client_id":"c"})", R"({"client_id":1,"refresh_token":"r"})"}) CHECK(!grant(bad));
}

void aChoice() {
    const std::string some = R"({"services":["calendar",7]})";
    CHECK(chosen(some, "calendar") && !chosen(some, "tasks") && !chosen(R"({"services":[]})", "calendar"));
    for (const char* none : {"", "{}", "[", R"({"services":null})"}) CHECK(chosen(none, "tasks"));
}

void someEvents() {
    const auto all = events(R"({"items":[
        {"status":"confirmed","summary":" Dinner ","location":"Alexanderplatz","start":{"dateTime":"2026-12-26T19:00:00+01:00"},"end":{"dateTime":"2026-12-26T21:30:00.000+01:00"}},
        {"status":"cancelled","summary":"Gone","start":{"dateTime":"2026-12-26T08:00:00Z"},"end":{"dateTime":"2026-12-26T09:00:00Z"}},
        {"start":{"date":"2026-12-26"},"end":{"date":"2026-12-28"}},
        {"summary":"One day","start":{"date":"2026-12-29"},"end":{"date":"2026-12-29"}},
        {"summary":"Backwards","start":{"dateTime":"2026-12-27T08:00:00Z"},"end":{"dateTime":"2026-12-27T07:00:00Z"}},
        {"summary":"Never","start":{"dateTime":"tomorrow"}}, {"summary":"Odd","start":{"dateTime":"2026-12-27T08:00:00+0100"}}, {"summary":"None","start":7}, 5]})");
    CHECK(all && all->size() == 4);
    if (!all || all->size() != 4) return;
    const auto& e = *all;
    CHECK(e[0].title == "(No title)" && e[0].allDay && utc(e[0].start) == "2026-12-25T23:00:00Z" && e[0].end - e[0].start == 2 * 86400);  // midnight in Berlin
    CHECK(e[1].title == "Dinner" && e[1].where == "Alexanderplatz" && !e[1].allDay && utc(e[1].start) == "2026-12-26T18:00:00Z" && e[1].end - e[1].start == 9000);
    CHECK(e[2].title == "Backwards" && e[2].end == e[2].start);
    CHECK(e[3].title == "One day" && e[3].end - e[3].start == 86400);
    CHECK(events("{}")->empty() && !events("[]") && !events("<html>") && !events(R"({"items":3})"));
}

void someTasks() {
    CHECK(lists(R"({"items":[{"id":"a","title":"Home"},{"title":"no id"},{"id":"b"}]})")->size() == 2);
    CHECK((*lists(R"({"items":[{"id":"b"}]})"))[0].title == "(No title)");
    const auto all = tasks(R"({"items":[
        {"id":"3","title":"Third","position":"003","status":"needsAction","due":"2026-12-28T00:00:00.000Z"},
        {"id":"1","title":"First","position":"001"},
        {"id":"1b","title":"below, second","position":"002","parent":"1"},
        {"id":"1a","title":"below, first","position":"001","parent":"1","due":"soon, some day"},
        {"id":"x","title":"Its own is done","position":"002","parent":"gone"},
        {"id":"d","title":"Done","position":"000","status":"completed"}, {"id":"h","position":"000","hidden":true}, {"id":"l","position":"000","deleted":true}]})");
    std::string in;
    for (const auto& t : *all) in += (t.under ? "-" : "") + t.title + (t.due.empty() ? "" : " " + t.due) + "|";
    CHECK(in == "First|-below, first|-below, second|Its own is done|Third 2026-12-28|");
}

void words() {
    CHECK(encode("a b&c=d/é") == "a%20b%26c%3Dd%2F%C3%A9");
    CHECK(cut("  aé  ", 9) == "aé" && cut("aé", 2) == "a" && cut("ab cd", 3) == "ab" && cut(" \n", 5).empty());
    CHECK(word("PERMISSION_DENIED <b>\n") == "PERMISSION_DENIEDb" && word(std::string(99, 'x')).size() == 40);
    // what Google's log may hold of its error word: a code it documents, nothing else (bugs.md #14)
    CHECK(code("invalid_grant") == "invalid_grant" && code("PERMISSION_DENIED") == "PERMISSION_DENIED" && code("") == "");
    CHECK(code("ya29.a0AbC-123") == "unlisted" && code("a@example.org") == "unlisted" && code("4/0AQlEd8x") == "unlisted");
    const int64_t before = 1774735200;  // 2026-03-28 23:00 in Berlin: the night after it is an hour short
    CHECK(midnight(before, 2) - midnight(before, 1) == 23 * 3600);
}
}  // namespace

int main() {
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);  // Berlin, without a table of zones
    tzset();
    aGrant(), aChoice(), someEvents(), someTasks(), words();
    std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
