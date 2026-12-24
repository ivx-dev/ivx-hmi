#pragma once

#include "Stations.h"

#include <optional>
#include <set>

// Radio Browser, a public directory of radio stations: what is asked of it, and what of its answer is taken. No network here.
// It is asked when a person looks for a station by its name, and is told that name and nothing else.
namespace ivx::radio {

constexpr const char* Directory = "https://de1.api.radio-browser.info";
constexpr size_t MostFound = 12;

std::string searchPath(std::string_view name);  // below Directory

// The stations whose name has every telling word of `name`, the most heard first, MP3 before the rest; each name once, at most MostFound. Only
// those whose codec is one of `plays`, the endings the player has a decoder for; MP3 always. Empty: the answer is none of the directory's. Anybody can write into the directory: only what outside() allows is taken.
std::optional<std::vector<Station>> readFound(const std::string& body, std::string_view name, const std::set<std::string>& plays = {});

bool same(const Station& a, const Station& b);  // by id, address or name: the directory has some stations five times
bool called(const Station& s, std::string_view name);  // has every telling word, or their beginnings

// http or https, and by its address not in this car nor in a home's network. (A name can still lead there: the player looks it up.)
bool outside(const std::string& url);

}  // namespace ivx::radio
