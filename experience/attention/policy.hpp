#pragma once
#include <cstddef>
#include <cstdint>

namespace ivx {
// A local, frozen EXP §5.1 cut after source-session reconciliation.
enum Rank : std::uint64_t { Call, Explicit, Gesture, Voice, Foreground, Notice, Background };
struct Claim {
    std::uint64_t source, id, activity, rank, expires, eligible;
};
constexpr std::size_t capacity = 64;
}

// Return the winning array index, -1 for no eligible claim, -2 for an invalid cut.
// This host ABI is private to the simulator. No service permission is issued.
extern "C" int ivx_select(const ivx::Claim* claims, std::size_t size,
                          std::uint64_t incumbent, std::uint64_t now);
