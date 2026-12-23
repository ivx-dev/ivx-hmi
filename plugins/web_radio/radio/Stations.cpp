#include "Stations.h"

#include <algorithm>

namespace ivx::radio {

const std::vector<Station>& stations() {
    static const std::vector<Station> list = {
        {"groove-salad", "SomaFM Groove Salad", "https://ice2.somafm.com/groovesalad-128-mp3", "ambient"},
        {"drone-zone", "SomaFM Drone Zone", "https://ice2.somafm.com/dronezone-128-mp3", "ambient"},
        {"secret-agent", "SomaFM Secret Agent", "https://ice2.somafm.com/secretagent-128-mp3", "lounge"},
        {"radio-paradise", "Radio Paradise", "https://stream.radioparadise.com/mp3-128", "eclectic"},
        {"swiss-jazz", "Radio Swiss Jazz", "https://stream.srg-ssr.ch/m/rsj/mp3_128", "jazz"},
    };
    return list;
}

namespace {

constexpr std::string_view Space = " \t\r\n";

std::string_view trim(std::string_view s, std::string_view of) {
    const auto first = s.find_first_not_of(of);
    return first == s.npos ? std::string_view() : s.substr(first, s.find_last_not_of(of) - first + 1);
}

// The words that name the station: small letters, no marks, without those that
// any station has.
std::string core(std::string_view s) {
    std::string kept;
    while (!(s = trim(s, Space)).empty()) {
        const auto end = std::min(s.find_first_of(Space), s.size());
        std::string word(trim(s.substr(0, end), ".,!?'\""));
        s.remove_prefix(end);
        for (auto& c : word)
            if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
        if (word.empty() || word == "radio" || word == "the" || word == "fm" || word == "station") continue;
        if (!kept.empty()) kept += ' ';
        kept += word;
    }
    return kept;
}

}  // namespace

const Station* find(const std::vector<Station>& list, std::string_view words) {
    const auto id = trim(words, Space);
    for (const auto& s : list)
        if (s.id == id) return &s;
    const auto name = core(words);
    if (name.empty()) return nullptr;
    for (const auto& s : list)
        if (core(s.name) == name) return &s;
    return nullptr;
}

}  // namespace ivx::radio
