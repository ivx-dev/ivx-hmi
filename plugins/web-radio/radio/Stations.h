#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace ivx::radio {

struct Station {
    std::string id, name, url, genre;
};

// The list is fixed: the car asks no directory, which would tell an outside
// service what the car listens to.
const std::vector<Station>& stations();

// By its id, or by its name as a person says it ("Swiss Jazz" is Radio Swiss
// Jazz); null when there is none.
const Station* find(const std::vector<Station>& list, std::string_view words);

}  // namespace ivx::radio
