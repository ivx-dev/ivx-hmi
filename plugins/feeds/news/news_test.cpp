#include "News.h"

#include "Backoff.h"

#include <cstdio>

using namespace ivx::feeds;
namespace {
int failed = 0;
#define CHECK(x) ((x) ? void() : (void)(++failed, std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x)))

struct Case {
    int64_t ms = 1000, wall = 1'800'000'000;
    std::vector<size_t> asked;
    int told = 0;
    bool anew = false;  // of the last one asked for
    News news{[this] { return ms; }, [this] { return wall; }, [this](size_t i, bool whole) { asked.push_back(i), anew = whole; }, [this] { ++told; },
              {{"a", "A News", "https://a.test/x"}, {"her", "The Herald", "https://h.test/x"}}};

    size_t pass(int64_t by) {  // time goes by; how many feeds were asked for
        asked.clear();
        ms += by, wall += by / 1000;
        news.tick();
        return asked.size();
    }
    Story story(const char* title, int64_t minutes, const char* summary = "") { return {title, summary, wall - minutes * 60}; }
    void both(std::vector<Story> a, std::vector<Story> b) {
        pass(0);
        news.got(0, {Fetched::New, std::move(a), {}});
        news.got(1, {Fetched::New, std::move(b), {}});
    }
    std::string titles(const Asked& q) {
        const auto s = news.stories(q);
        if (!s) return "no such publisher";
        std::string out;
        for (const auto& i : *s) out += i.story.title + ";";
        return out;
    }
};

void phases() {
    Case c;
    CHECK(c.news.phase() == Phase::Loading && c.news.revision() == 1);
    CHECK(c.pass(0) == 2);
    CHECK(c.pass(1000) == 0);  // asked once, however long it takes
    c.news.got(0, {Fetched::Unreachable, {}, {}});
    CHECK(c.news.phase() == Phase::Loading);  // the other may still come
    c.news.got(1, {Fetched::Unreachable, {}, {}});
    CHECK(c.news.phase() == Phase::Offline && c.told == 2 && c.news.revision() == 3);
    c.pass(News::Retry);
    c.news.got(0, {Fetched::Unreachable, {}, {}});
    CHECK(c.told == 2);  // nothing new
    c.news.got(1, {Fetched::New, {c.story("x", 1)}, {}});
    CHECK(c.news.phase() == Phase::Ready && c.told == 3);
    c.news.got(1, {Fetched::New, {}, {}});  // nobody asked for that
    CHECK(c.told == 3 && c.titles({}) == "x;");
}

void again() {
    Case c;
    c.both({c.story("x", 1)}, {});
    const int told = c.told;
    CHECK(c.pass(News::Again - 1) == 0);
    CHECK(c.pass(1) == 2);
    c.news.got(0, {Fetched::NotChanged, {}, {}});
    c.news.got(1, {Fetched::New, {}, {}});
    CHECK(c.told == told);
    CHECK(c.titles({}) == "x;" && c.news.source(0).read == c.wall);

    // The network goes: what there is stays for an hour, and the feed is asked again after 1 s, twice as long each time,
    // never more than a minute (common/net/Backoff.h).
    c.pass(News::Again);
    CHECK(!c.anew || c.asked.back() == 1);
    int64_t gone = News::Again;
    int64_t wait = 1000;
    while (gone <= News::Held + 60'000) {
        c.news.got(0, {Fetched::Unreachable, {}, {}});
        CHECK(c.pass(wait - 1) == 0 && c.pass(1) == 1);
        gone += wait;
        CHECK(c.titles({}) == (gone > News::Held ? "" : "x;") && c.anew == (gone > News::Held));
        wait = std::min<int64_t>(wait * 2, 60'000);
    }
    CHECK(gone > News::Held && c.told == told + 2);  // not to be reached; given up
    c.news.got(0, {Fetched::New, {c.story("x", 1)}, {}});  // back: the next failure is the first again
    c.news.got(1, {Fetched::NotChanged, {}, {}});
    c.pass(News::Again);
    c.news.got(0, {Fetched::NotAFeed, {}, {}});
    CHECK(c.pass(News::Retry) == 1);
    c.news.got(0, {Fetched::Refused, {}, {}});
    c.news.got(1, {Fetched::Refused, {}, {}});
    CHECK(c.news.phase() == Phase::Offline);
    CHECK(c.pass(News::Refused - 1) == 0 && c.pass(1) == 2);
}

// The network changes: a feed that was not reached is asked at once; one whose server answered wrongly is not.
void aChangeOfTheNetwork() {
    Case c;
    c.both({c.story("x", 1)}, {});
    c.pass(News::Again);
    c.news.got(0, {Fetched::Unreachable, {}, {}});
    c.news.got(1, {Fetched::NotAFeed, {}, {}});
    c.news.netChanged();
    CHECK(c.pass(0) == 1 && c.asked[0] == 0);
    c.news.netChanged();
    CHECK(c.pass(0) == 0);  // asked already, and the other waits its own
    c.news.got(0, {Fetched::NotChanged, {}, {}});
    c.news.netChanged();
    CHECK(c.pass(0) == 0 && c.pass(News::Retry) == 1 && c.asked[0] == 1);
}

void choice() {
    Case c;
    c.both({c.story("Rain on Monday", 5, "The Danube rises."), c.story("Two", 10), c.story("Three", 15), c.story("Old", 49 * 60)},
           {c.story("RAIN, on Monday!", 1), c.story("Match report", 12), {"No date", "", 0}, c.story("From tomorrow", -600)});
    CHECK(c.titles({}) == "RAIN, on Monday!;Two;Match report;Three;");           // two of each, one of a kind
    CHECK(c.titles({.top = 2}) == "RAIN, on Monday!;Two;");
    CHECK(c.titles({.top = 0}) == "");
    CHECK(c.titles({.top = 9, .each = 0}) == "RAIN, on Monday!;Two;Match report;Three;No date;From tomorrow;");
    CHECK(c.titles({.publisher = "the herald"}) == "RAIN, on Monday!;Match report;No date;From tomorrow;");  // all of one
    CHECK(c.titles({.publisher = "Herald"}) == c.titles({.publisher = "her"}));
    CHECK(c.titles({.publisher = "A News"}) == "Rain on Monday;Two;Three;");
    CHECK(c.titles({.publisher = "Times"}) == "no such publisher");
    CHECK(c.titles({.publisher = "he"}) == "no such publisher");                   // no part of a word
    CHECK(c.titles({.words = "danube rain"}) == "Rain on Monday;");
    CHECK(c.titles({.words = "ain"}) == "");
    CHECK(c.titles({.words = "match, REPORT"}) == "Match report;");
    CHECK(c.titles({.words = "  "}) == c.titles({}));
    const auto s = *c.news.stories({.top = 9, .each = 0});
    CHECK(c.news.minutes(s[0].story) == 1 && c.news.minutes(s.back().story) == -1);
}

void chosen() {
    Case c;
    c.both({c.story("x", 1)}, {c.story("y", 2)});
    const int told = c.told;
    c.news.choose({true, true});
    CHECK(c.told == told);
    c.news.choose({true, false});
    CHECK(c.told == told + 1 && c.titles({}) == "x;" && c.titles({.publisher = "Herald"}) == "no such publisher");
    CHECK(c.pass(News::Again) == 1 && c.asked[0] == 0 && c.news.phase() == Phase::Ready);
    c.news.choose({false, false});  // while the first is being read
    CHECK(c.news.phase() == Phase::NoneOn && c.titles({}) == "" && c.pass(News::Again) == 0);
    c.news.choose({true, false});
    c.news.got(0, {Fetched::New, {c.story("before", 1)}, {}});  // of the time before it was switched off
    CHECK(c.titles({}) == "" && c.news.phase() == Phase::Loading);
    CHECK(c.pass(0) == 1 && c.anew);
    c.news.got(0, {Fetched::New, {c.story("z", 1)}, {}});
    CHECK(c.titles({}) == "z;" && c.news.phase() == Phase::Ready);
}

void oneStory() {
    Case c;
    c.both({c.story("x", 1), c.story("y", 2)}, {c.story("x", 3)});
    const auto its = [&](size_t of, const char* title) { return keyOf(c.news.list()[of].name, title); };
    const auto at = [&](const std::string& key) {
        const auto one = c.news.story(key);
        return one ? int(one->publisher) : -1;
    };
    CHECK(its(0, "x").size() == 16 && its(0, "x") != its(0, "y") && its(0, "x") != its(1, "x"));
    CHECK(at(its(0, "x")) == 0 && at(its(1, "x")) == 1 && c.news.story(its(0, "y"))->story.title == "y");
    CHECK(at("") == -1 && at("x") == -1 && at(its(0, "z")) == -1);
    c.news.choose({false, true});
    CHECK(at(its(0, "x")) == -1 && at(its(1, "x")) == 1);
}

void list() {
    for (const auto& p : publishers()) {
        CHECK(p.url.rfind("https://", 0) == 0);
        News n([] { return int64_t(0); }, [] { return int64_t(0); }, [](size_t, bool) {}, [] {});
        CHECK(n.stories({.publisher = p.name}) && n.stories({.publisher = p.id}));
    }
}
}  // namespace

int main() {
    ivx::net::retryJitter = [] { return 1.0; };
    phases(), again(), aChangeOfTheNetwork(), choice(), chosen(), oneStory(), list();
    std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
