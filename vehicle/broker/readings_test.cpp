// When a number counts (Readings.h).
#include "Readings.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

int main() {
    using ivx::vehicle::Readings;
    Readings r;
    CHECK(!r.at(0, 0));
    r.take(0, 21.5f, 100, 1000);
    CHECK(!r.at(0, 1000));  // what the Databroker held already: how old, nobody knows
    r.take(0, 21.5f, 100, 1100);
    CHECK(!r.at(0, 1100));
    r.take(0, 21.5f, 200, 1200);  // the same value, published again
    CHECK(r.at(0, 1200) == 21.5f && r.at(0, 1200 + Readings::Age - 1) == 21.5f && !r.at(0, 1200 + Readings::Age));
    CHECK(!r.at(1, 1200));
    r.take(0, 22.f, 50, 2000);  // the Databroker's clock was set back
    CHECK(r.at(0, 6999) == 22.f && !r.at(0, 7000));
    r.take(0, std::nullopt, 60, 2100);  // the provider says that it has none
    CHECK(!r.at(0, 2100));
    r.take(0, 23.f, 70, 2200);
    CHECK(r.at(0, 2200) == 23.f);
    for (const float wrong : {-61.f, 101.f, NAN, INFINITY}) {
        r.take(0, 20.f, 1, 3000);
        CHECK(r.at(0, 3000));
        r.take(0, wrong, 2, 3000);
        CHECK(!r.at(0, 3000));
    }
    r.take(4, 0.f, 1, 3000);
    r.take(4, 0.f, 2, 3000);
    CHECK(r.at(4, 3000) == 0.f);  // a fan that is off
    r.restart();
    CHECK(!r.at(4, 3000));
    r.take(4, 10.f, 3, 3100);
    CHECK(!r.at(4, 3100));
    std::puts("PASS a number counts when it was published while we listened, for five seconds, and only inside its limits");
}
