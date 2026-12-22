// Runs fuzz.cpp's property (the winner does not depend on delivery order) on
// 10000 pseudo-random cuts of up to 400 bytes, seed 42: the bounds the old
// ivx-experience stress job gave libFuzzer (-runs=10000 -max_len=400 -seed=42).
// Deterministic, so it runs in every host CI; the toolchain here is GCC, which
// has no libFuzzer.
#include <cstddef>
#include <cstdint>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* bytes, std::size_t size);

int main() {
    std::uint64_t state = 42;
    auto next = [&state] {  // xorshift64
        state ^= state << 13;
        state ^= state >> 7;
        state ^= state << 17;
        return state;
    };
    std::vector<std::uint8_t> input;
    for (int run = 0; run < 10000; ++run) {
        input.resize(next() % 401);
        for (auto& b : input) b = static_cast<std::uint8_t>(next());
        LLVMFuzzerTestOneInput(input.data(), input.size());
    }
    return 0;
}
