#include "policy.hpp"
#include <tuple>

int ivx_select(const ivx::Claim* claims, std::size_t size,
               std::uint64_t incumbent, std::uint64_t now) {
    if (size > ivx::capacity || (size && !claims)) return -2;
    const auto key = [incumbent](const ivx::Claim& c) {
        return std::make_tuple(c.rank, c.activity != incumbent, c.source, c.id);
    };
    int chosen = -1;
    for (std::size_t i = 0; i < size; ++i) {
        const auto& c = claims[i];
        if (!c.source || !c.id || !c.activity || c.eligible > 1 || c.rank > ivx::Background)
            return -2;
        for (std::size_t j = 0; j < i; ++j) {
            if (claims[j].source == c.source && claims[j].id == c.id) return -2;
        }
        if (!c.eligible || now >= c.expires) continue;
        if (chosen < 0 || key(c) < key(claims[chosen])) chosen = static_cast<int>(i);
    }
    return chosen;
}
