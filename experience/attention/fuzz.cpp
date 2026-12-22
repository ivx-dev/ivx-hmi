#include "policy.hpp"
#include <algorithm>
#include <cstdlib>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* bytes, std::size_t size) {
    std::vector<ivx::Claim> cut;
    while (size >= 6 && cut.size() <= ivx::capacity) {
        cut.push_back({bytes[0], bytes[1], bytes[2], bytes[3] % 8u, bytes[4], bytes[5] % 2u});
        bytes += 6;
        size -= 6;
    }
    const auto select = [&]() {
        return ivx_select(cut.data(), cut.size(), 1, 50);
    };
    const int first = select();
    std::reverse(cut.begin(), cut.end());
    const int second = select();
    if (first < 0 ? first != second : second != static_cast<int>(cut.size()) - first - 1)
        std::abort();
    return 0;
}
