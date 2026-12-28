// When it asks, for where, and when it must not.
#include "Source.h"

#include "Backoff.h"

#include <cstdio>
#include <cstdlib>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

using namespace ivx::weather;

static const Area kOslo{599, 108};

static Answer good(const char* expires = "Wed, 23 Dec 2026 13:00:00 GMT") {
    return {.status = 200,
            .body = R"({"properties":{"timeseries":[{"time":"2026-12-23T12:00:00Z","data":{"instant":{"details":)"
                    R"({"air_temperature":3}}}}]}})",
            .date = "Wed, 23 Dec 2026 12:00:00 GMT", .expires = expires, .lastModified = "M1"};
}
static Answer status(int s) { return {.status = s, .body = "", .date = "", .expires = "", .lastModified = ""}; }
// One that has its first forecast, taken at 1000.
static Source ready() {
    Source s;
    s.place(kOslo, 1000);
    const auto r = s.due(1000);
    CHECK(r);
    s.take(r->number, good(), 1000);
    CHECK(s.state(1000) == State::Ready && s.steps(1000).size() == 1);
    return s;
}

int main() {
    ivx::net::retryJitter = [] { return 1.0; };
    {
        Source s;
        CHECK(!s.due(0) && s.state(0) == State::NoPlace && s.wants(0));
        s.place(kOslo, 0);
        const auto r = s.due(0);
        CHECK(r && s.state(0) == State::Loading);
        CHECK(r->url == "https://api.met.no/weatherapi/locationforecast/2.0/complete?lat=59.9&lon=10.8");
        CHECK(r->modifiedSince.empty());
        CHECK(!s.due(0) && !s.wants(0));  // one at a time
        s.take(r->number, good(), 1);
        CHECK(!s.wants(3600) && s.wants(3601));
        s.place({}, 3601);  // it is not asked with the place of before
        CHECK(!s.due(3601) && s.wants(3602));
    }
    // The address.
    for (const auto& [area, words] : {std::pair{Area{-5, -1791}, "lat=-0.5&lon=-179.1"}, std::pair{Area{0, 0}, "lat=0.0&lon=0.0"}}) {
        Source s;
        s.place(area, 0);
        CHECK(s.due(0)->url.ends_with(words));
    }
    CHECK(valid({900, -1800}) && !valid({901, 0}) && !valid({0, 1801}) && !valid({-901, 0}));
    {
        Source s;
        s.place(Area{2000, 0}, 0);
        CHECK(s.state(0) == State::NoPlace);
    }

    // How long an answer is fresh.
    CHECK(freshFor("Wed, 23 Dec 2026 12:00:00 GMT", "Wed, 23 Dec 2026 12:34:00 GMT") == 34 * 60);
    CHECK(freshFor("Wed, 23 Dec 2026 12:00:00 GMT", "Wed, 23 Dec 2026 11:00:00 GMT") == 0);
    CHECK(freshFor("", "Wed, 23 Dec 2026 11:00:00 GMT") == 0 && freshFor("x", "y") == 0);
    {
        Source s = ready();
        CHECK(!s.due(1000 + 3599));
        const auto r = s.due(1000 + 3600);
        CHECK(r && r->modifiedSince == "M1");
        CHECK(s.state(4600) == State::Ready);  // the old one is shown meanwhile
        s.take(r->number, status(304), 4600);
        CHECK(s.age(4600) == 0 && s.steps(4600).size() == 1);
        CHECK(!s.due(4600 + Source::kLeast - 1) && s.due(4600 + Source::kLeast));
    }
    {
        Source s;
        s.place(kOslo, 0);
        s.take(s.due(0)->number, good("Wed, 23 Dec 2037 12:00:00 GMT"), 0);
        CHECK(!s.due(Source::kMost - 1) && s.due(Source::kMost));
    }

    // Failures: again after 1, 2, 4 ... 30 minutes, and what we have stays for six hours.
    {
        Source s = ready();
        int64_t now = 4600;
        for (int64_t wait : {60, 120, 240, 480, 960, 1800, 1800}) {
            const auto r = s.due(now);
            CHECK(r);
            s.take(r->number, status(500), now);
            CHECK(s.why().find("500") != std::string::npos && s.state(now) == State::Ready);
            CHECK(!s.due(now + wait - 1));
            now += wait;
        }
        CHECK(s.state(1000 + Source::kKept - 1) == State::Ready);
        CHECK(s.state(1000 + Source::kKept) == State::Unreachable && s.steps(1000 + Source::kKept).empty());
        now = 1000 + Source::kKept;
        const auto r = s.due(now);
        CHECK(r && r->modifiedSince.empty());  // too old to be stood by
        s.take(r->number, status(304), now);   // "not changed", and we have nothing
        CHECK(s.state(now) == State::Unreachable && s.why().find("304") != std::string::npos);
    }
    // An answer between: the next failure waits a minute again, not half an hour.
    {
        Source s = ready();
        int64_t now = 4600;
        for (int i = 0; i < 6; ++i, now += 1800) s.take(s.due(now)->number, status(500), now);
        s.take(s.due(now)->number, good(), now);
        std::optional<Request> again;
        while (!(again = s.due(++now))) {}
        s.take(again->number, status(500), now);
        CHECK(!s.due(now + 59) && s.due(now + 60));
    }
    {
        Source s;
        s.place(kOslo, 0);
        s.take(s.due(0)->number, status(429), 0);
        CHECK(s.state(0) == State::Unreachable && !s.due(Source::kLeast - 1) && s.due(Source::kLeast));
    }
    // The service itself, also while an old forecast is still shown.
    {
        Source s;
        s.place(kOslo, 0);
        CHECK(s.service() == Service::Untried);
        s.take(s.due(0)->number, good(), 0);
        CHECK(s.service() == Service::Well);
        s.place(Area{500, 0}, 1);  // another place, the same service
        CHECK(s.service() == Service::Well);
        const auto there = s.due(1);
        CHECK(there);
        s.take(there->number, good(), 1);
        s.take(s.due(3700)->number, status(500), 3700);
        CHECK(s.state(3700) == State::Ready && s.service() == Service::Unreachable);
        s.take(s.due(3800)->number, status(403), 3800);
        CHECK(s.state(3800) == State::Ready && s.service() == Service::Refuses);
        s.take(s.due(6000)->number, good(), 6000);
        CHECK(s.service() == Service::Well);
    }
    {
        Source s;
        s.place(kOslo, 0);
        auto answer = good();
        answer.body = "<html>";
        s.take(s.due(0)->number, answer, 0);
        CHECK(s.state(0) == State::Unreachable && s.why().find("no forecast") != std::string::npos);
        // It went well once: the next failure is tried again soon.
        s.take(s.due(60)->number, good(), 60);
        CHECK(s.why().empty());
        s.take(s.due(3660)->number, status(0), 3660);
        CHECK(!s.due(3660) && s.due(3661));
    }
    // A car that starts with no network: nothing answers, and it is asked again 1, 2, 4 ... s later, never more than a
    // minute; the network comes, and it is read at the next try, with no restart. CONTROL: an error the service
    // answered waits its minute and longer, as before.
    {
        Source s;
        s.place(kOslo, 0);
        int64_t now = 0;
        for (int64_t wait : {1, 2, 4, 8, 16, 32, 60, 60}) {
            s.take(s.due(now)->number, status(0), now);
            CHECK(s.state(now) == State::Unreachable && s.service() == Service::Unreachable);
            CHECK(!s.due(now + wait - 1));
            now += wait;
        }
        s.take(s.due(now)->number, good(), now);
        CHECK(s.state(now) == State::Ready && s.why().empty());
        Source e;
        e.place(kOslo, 0);
        e.take(e.due(0)->number, status(503), 0);
        CHECK(!e.due(59) && !e.wants(59));
    }
    // A change of the network asks a service that did not answer at once. CONTROL: not one that answered well, nor
    // one that refused us, nor while a request is under way.
    {
        Source s;
        s.place(kOslo, 0);
        s.take(s.due(0)->number, status(0), 0);
        s.take(s.due(1)->number, status(0), 1);
        s.take(s.due(3)->number, status(0), 3);  // the next try at 7
        s.netChanged(4);
        const auto r = s.due(4);
        CHECK(r);
        s.netChanged(4);  // under way: nothing more
        CHECK(!s.due(4));
        s.take(r->number, good(), 4);
        s.netChanged(5);
        CHECK(!s.due(5));
        Source no;
        no.place(kOslo, 0);
        no.take(no.due(0)->number, status(429), 0);
        no.netChanged(1);
        CHECK(!no.due(1));
    }
    // No answer at all, and one that comes too late.
    {
        Source s;
        s.place(kOslo, 0);
        const auto r = s.due(0);
        CHECK(!s.due(Source::kTimeout - 1) && s.state(59) == State::Loading);
        CHECK(!s.due(Source::kTimeout) && s.state(60) == State::Unreachable);
        s.take(r->number, good(), 61);
        CHECK(s.state(61) == State::Unreachable);
        const auto again = s.due(120);
        CHECK(again && again->number != r->number);
        s.take(r->number, good(), 121);
        CHECK(s.steps(121).empty());
        s.take(again->number, good(), 122);
        CHECK(s.state(122) == State::Ready);
    }

    // The car drives.
    {
        Source s = ready();
        for (Area beside : {Area{600, 109}, Area{598, 107}, kOslo}) {
            s.place(beside, 1001);
            CHECK(s.state(1001) == State::Ready && !s.due(1001));
        }
        s.place(Area{600, 109}, 1001);
        const auto there = s.due(4600);
        CHECK(there && there->url.ends_with("lat=60.0&lon=10.9") && there->modifiedSince.empty());
        s.take(there->number, good(), 4600);
        s.place(Area{602, 109}, 4601);  // two on: another forecast, and at once
        CHECK(s.state(4601) == State::Loading && s.steps(4601).empty() && s.due(4601));
    }
    {
        Source s = ready();
        const auto r = s.due(4600);
        s.place(Area{500, 0}, 4601);  // while the answer is on its way
        s.take(r->number, good(), 4602);
        CHECK(s.steps(4602).empty());
    }
    {
        Source s = ready();
        s.place({}, 2000);  // a tunnel
        CHECK(s.state(2000) == State::Ready && !s.due(9000));
        CHECK(s.state(1000 + Source::kKept) == State::NoPlace);
    }
    {
        Source s;  // the date line
        s.place(Area{-170, 1800}, 0);
        s.take(s.due(0)->number, good(), 0);
        s.place(Area{-170, -1799}, 1);
        CHECK(s.state(1) == State::Ready);
    }
    std::puts("source: ok");
}
