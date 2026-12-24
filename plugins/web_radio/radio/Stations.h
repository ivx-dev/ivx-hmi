#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace ivx::radio {

struct Station {
    std::string id, name, url, genre;
};

// The car's own. What a person finds by its name (Directory.h) comes after them.
const std::vector<Station>& stations();

// The words that name a station: small letters, no marks, one space between, without those that any station has.
std::string telling(std::string_view words);

// By its id, or by its name as a person says it ("Swiss Jazz" is Radio Swiss
// Jazz); null when there is none.
const Station* find(const std::vector<Station>& list, std::string_view words);

}  // namespace ivx::radio
