// When a number counts (Readings.h).
#include "Readings.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

int main() {
    using namespace ivx::vehicle;
    const Row Air{"air", Kind::Float, -60, 100}, Seat{"seat", Kind::Word, 0, 1, false, {"EMPTY", "OCCUPIED"}, 3000, true};
    const std::vector<Row> rows{Air, Air, Air, Air, {"fan", Kind::Whole, 0, 100}, Seat, Seat};
    Readings r(rows);
    CHECK(!r.at(0, 0));
    r.take(0, 21.5f, 100, 1000);
    CHECK(!r.at(0, 1000));  // what the Databroker held already: how old, nobody knows
    r.take(0, 21.5f, 100, 1100);
    CHECK(!r.at(0, 1100));
    r.take(0, 21.5f, 200, 1200);  // the same value, published again
    CHECK(r.at(0, 1200) == 21.5f && r.at(0, 1200 + r.rows()[0].age - 1) == 21.5f && !r.at(0, 1200 + r.rows()[0].age));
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
    Readings seats(rows, 100);
    const auto stay = [&](uint64_t now) { const auto is = seats.at(5, now); return is ? int(is->stay) : -1; };
    seats.take(5, 1.f, 1, 1000);
    CHECK(stay(1000) == -1);
    seats.take(5, 1.f, 2, 1000);
    CHECK(stay(1000) == 101 && stay(3999) == 101 && stay(4000) == -1);
    seats.take(5, 1.f, 3, 3999);
    CHECK(stay(6998) == 101);  // published in time: the same stay
    seats.take(5, 1.f, 4, 6999);
    CHECK(stay(6999) == 102);  // a moment too late: somebody else may sit there
    seats.take(5, 0.f, 5, 7000);
    CHECK(stay(7000) == 0 && seats.at(5, 7000) == 0.f);
    seats.take(5, 1.f, 6, 7100);
    CHECK(stay(7100) == 103);
    seats.take(5, std::nullopt, 7, 7200);
    seats.take(5, 1.f, 8, 7300);
    CHECK(stay(7300) == 104);
    seats.take(6, 1.f, 1, 7300);
    seats.take(6, 1.f, 2, 7300);
    CHECK(seats.at(6, 7300)->stay == 105 && stay(7300) == 104);
    seats.restart();
    seats.take(5, 1.f, 9, 7400);
    seats.take(5, 1.f, 10, 7500);
    CHECK(stay(7500) == 106);  // the connection was lost between
    Row brand{"brand", Kind::Word, 0, 1, false, {"IVX", "OTHER"}};
    brand.fixed = true;
    Readings car({brand});
    car.take(0, 1.f, 1, 1000);
    CHECK(car.at(0, 1000) == 1.f && car.at(0, 1000000000) == 1.f);
    car.take(0, std::nullopt, 2, 2000);
    CHECK(!car.at(0, 2000));
    car.take(0, 0.f, 3, 3000);
    CHECK(car.at(0, 3000) == 0.f);
    car.restart();
    CHECK(!car.at(0, 3001));
    std::puts("PASS what is fixed in a car counts as the Databroker holds it, until the connection ends");
    std::puts("PASS a stay is one unbroken stretch of taken, and no number comes twice");
    std::puts("PASS a number counts when it was published while we listened, for five seconds, and only inside its limits");
}
