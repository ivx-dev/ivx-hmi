#include "policy.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>

static void check(bool result) {
    if (!result) std::abort();
}

int main() {
    using namespace ivx;
    std::array<Claim, 4> claims{{
        {1, 1, 10, Foreground, 100, 1}, {2, 1, 20, Foreground, 100, 1},
        {3, 1, 30, Call, 50, 1}, {4, 1, 40, Explicit, 110, 0}}};
    do {
        auto winner = [&](int incumbent, int now) {
            int index = ivx_select(claims.data(), claims.size(), incumbent, now);
            check(index >= 0);
            return claims[index].source;
        };
        check(winner(0, 49) == 3);
        check(winner(0, 50) == 1);
        check(winner(20, 50) == 2);
        check(ivx_select(claims.data(), claims.size(), 0, 100) == -1);
    } while (std::next_permutation(claims.begin(), claims.end(),
             [](auto a, auto b) { return a.source < b.source; }));
    check(ivx_select(nullptr, 0, 0, 0) == -1);
    check(ivx_select(nullptr, 1, 0, 0) == -2);
    check(ivx_select(claims.data(), capacity + 1, 0, 0) == -2);
    claims[1] = claims[0];
    check(ivx_select(claims.data(), 2, 0, 0) == -2);
    claims[0].rank = 99;
    check(ivx_select(claims.data(), 1, 0, 0) == -2);
}
