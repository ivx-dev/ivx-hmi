// What becomes of a request (Requests.h), with a clock of our own.
#include "Requests.h"

#include <cstdio>
#include <cstdlib>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

int main() {
    using ivx::vehicle::Requests;
    using Phase = Requests::Phase;
    using namespace std::chrono_literals;
    const Requests::Time t0{};
    const std::string Temp = "driver set", Fan = "driver fan";
    {
        Requests r;
        CHECK(r.phase(Temp) == Phase::None && !r.open() && r.ahead(Temp, 21.f) == 21.f && !r.ahead(Temp, std::nullopt));
        const auto n = r.ask(Temp, 23, 21.f, t0);
        CHECK(r.phase(Temp) == Phase::Asked && r.open() && r.ahead(Temp, 21.f) == 23.f && r.phase(Fan) == Phase::None);
        r.settle({{Temp, 23.f}}, t0 + 10ms);
        CHECK(r.phase(Temp) == Phase::Asked);  // it is so, but ours is not on its way: not by us
        r.settle({{Temp, 25.f}}, t0 + 10ms);
        CHECK(r.phase(Temp) == Phase::Asked);
        CHECK(r.next(Temp, n) == 23.f && !r.next(Temp, n + 1) && !r.next(Fan, n));
        r.sent(Temp, n, true);
        r.settle({{Temp, 21.f}, {Fan, 10.f}}, t0 + 20ms);
        CHECK(r.phase(Temp) == Phase::Asked && r.phase(Fan) == Phase::None);  // still what it was
        r.settle({{Temp, std::nullopt}}, t0 + 30ms);
        CHECK(r.phase(Temp) == Phase::Asked);
        r.settle({{Temp, 23.04f}}, t0 + 40ms);
        CHECK(r.phase(Temp) == Phase::Confirmed && !r.open() && r.ahead(Temp, 22.f) == 22.f);
        r.settle({{Temp, 23.f}}, t0 + 1h);
        CHECK(r.phase(Temp) == Phase::Confirmed);
        r.settle({{Temp, 23.06f}}, t0 + 1h);
        CHECK(r.phase(Temp) == Phase::Overtaken);
        r.settle({{Temp, 23.f}}, t0 + 1h);
        CHECK(r.phase(Temp) == Phase::Overtaken);  // set back by that hand, not by us
    }
    std::puts("PASS RQ-01 done is what the vehicle reports, after it was handed on; a hand later overtakes it");
    {
        Requests r;
        r.sent(Temp, r.ask(Temp, 23, 21.f, t0), true);
        r.settle({{Temp, 21.f}}, t0 + 2999ms);
        CHECK(r.phase(Temp) == Phase::Asked);
        r.settle({}, t0 + 3s);  // also when nobody reports it any more
        CHECK(r.phase(Temp) == Phase::NotSeen && !r.open());
        r.settle({{Temp, 24.f}}, t0 + 4s);
        CHECK(r.phase(Temp) == Phase::NotSeen);  // it was never seen to be ours, so nobody took it from us
        r.settle({{Temp, 23.f}}, t0 + 5s);
        CHECK(r.phase(Temp) == Phase::Confirmed);
        const auto n = r.ask(Fan, 40, std::nullopt, t0);
        r.sent(Fan, n, false);
        CHECK(r.phase(Fan) == Phase::Refused);
        r.settle({{Fan, 40.f}}, t0 + 10s);
        CHECK(r.phase(Fan) == Phase::Refused);
    }
    std::puts("PASS RQ-02 not reported in time is not seen, and may still come; refused stays refused");
    {
        Requests r;
        const auto one = r.ask(Temp, 20, 21.f, t0), two = r.ask(Temp, 24, 21.f, t0 + 100ms);
        CHECK(!r.next(Temp, one) && r.next(Temp, two) == 24.f);
        r.sent(Temp, one, false);
        CHECK(r.phase(Temp) == Phase::Asked);  // an older one's end is nobody's
        r.sent(Temp, two, true);
        r.settle({{Temp, 20.f}}, t0 + 200ms);
        CHECK(r.phase(Temp) == Phase::Asked);  // it comes by the one before
        r.settle({{Temp, 18.f}}, t0 + 300ms);
        CHECK(r.phase(Temp) == Phase::Overtaken);
        r.sent(Temp, r.ask(Temp, 24, 18.f, t0 + 1s), true);
        r.settle({{Temp, 20.f}}, t0 + 2s);
        CHECK(r.phase(Temp) == Phase::Overtaken);  // what was asked before that hand is forgotten
    }
    std::puts("PASS RQ-03 of two requests the last one counts, and what was asked just before it is nobody's hand");
}
