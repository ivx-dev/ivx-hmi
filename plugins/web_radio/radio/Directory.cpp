#include "Directory.h"

#include <algorithm>
#include <arpa/inet.h>
#include <nlohmann/json.hpp>

namespace ivx::radio {
namespace {

std::string small(std::string_view s) {
    std::string out(s);
    for (auto& c : out)
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return out;
}

// Of a text from outside: one line, without marks of control, no longer than `most` bytes, and never half a character.
std::string plain(const std::string& from, size_t most) {
    std::string out;
    for (const char c : from) {
        const bool space = static_cast<unsigned char>(c) <= 0x20 || c == 0x7f;
        if (!space) out += c;
        else if (!out.empty() && out.back() != ' ') out += ' ';
    }
    if (out.size() > most) {
        size_t n = most;
        while (n && (static_cast<unsigned char>(out[n]) & 0xC0) == 0x80) --n;
        out.resize(n);
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

std::string text(const nlohmann::json& x, const char* key) {
    const auto at = x.find(key);
    return at != x.end() && at->is_string() ? at->get<std::string>() : std::string();
}

bool uuid(const std::string& s) {
    return s.size() == 36 && std::all_of(s.begin(), s.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || c == '-'; });
}

}  // namespace

std::string searchPath(std::string_view name) {
    std::string asked;
    for (const char c : name) {
        const bool as = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '.' || c == '_';
        char hex[4];
        std::snprintf(hex, sizeof hex, "%%%02X", static_cast<unsigned char>(c));
        asked += as ? std::string(1, c) : hex;
    }
    return "/json/stations/search?name=" + asked + "&order=clickcount&reverse=true&hidebroken=true&limit=40";
}

bool same(const Station& a, const Station& b) { return a.id == b.id || a.url == b.url || small(a.name) == small(b.name); }

bool called(const Station& s, std::string_view name) {
    const auto has = " " + small(s.name);
    const auto wanted = telling(name);
    size_t words = 0;
    for (size_t at = 0; at < wanted.size(); ++words) {
        const auto end = std::min(wanted.find(' ', at), wanted.size());
        if (has.find(" " + wanted.substr(at, end - at)) == has.npos) return false;
        at = end + 1;
    }
    return words > 0;
}

bool outside(const std::string& url) {
    const size_t from = url.rfind("https://", 0) == 0 ? 8 : url.rfind("http://", 0) == 0 ? 7 : 0;
    if (!from || url.size() > 500) return false;
    if (std::any_of(url.begin(), url.end(), [](unsigned char c) { return c <= 0x20 || c >= 0x7f || c == '\\'; })) return false;
    const auto whole = url.substr(from, std::min(url.find_first_of("/?#", from), url.size()) - from);
    if (whole.find('@') != whole.npos || whole.find('[') != whole.npos) return false;
    auto host = small(whole.substr(0, whole.find(':')));
    if (!host.empty() && host.back() == '.') host.pop_back();
    const auto dot = host.rfind('.');
    if (dot == host.npos || dot + 1 == host.size()) return false;
    const auto last = host.substr(dot + 1);
    if (last[0] >= '0' && last[0] <= '9') {  // an address: in its one plain form, and a public one
        in_addr a{};
        if (::inet_pton(AF_INET, host.c_str(), &a) != 1) return false;
        const uint32_t ip = ntohl(a.s_addr);
        const auto in = [ip](uint32_t net, int bits) { return ip >> (32 - bits) == net >> (32 - bits); };
        return !(in(0, 8) || in(0x0A000000, 8) || in(0x64400000, 10) || in(0x7F000000, 8) || in(0xA9FE0000, 16) || in(0xAC100000, 12) ||
                 in(0xC0A80000, 16) || ip >= 0xE0000000);
    }
    for (const char* home : {"local", "localhost", "lan", "home", "internal", "intranet", "arpa"})
        if (last == home) return false;
    return true;
}

std::optional<std::vector<Station>> readFound(const std::string& body, std::string_view name, const std::set<std::string>& plays) {
    const auto all = nlohmann::json::parse(body, nullptr, false);
    if (!all.is_array()) return std::nullopt;
    std::vector<Station> first, rest;
    for (const auto& x : all) {
        if (!x.is_object() || !uuid(text(x, "stationuuid"))) continue;
        if (const auto hls = x.find("hls"); hls != x.end() && *hls != 0) continue;  // a playlist of pieces, not a stream
        auto codec = small(text(x, "codec"));  // "MP3", "AAC+", "OGG", "AAC,H.264", "UNKNOWN"
        if (!codec.empty() && codec.back() == '+') codec.pop_back();
        if (codec != "mp3" && !plays.count(codec)) continue;
        const auto tags = text(x, "tags");
        Station s{"rb-" + text(x, "stationuuid"), plain(text(x, "name"), 95), text(x, "url_resolved"), plain(tags.substr(0, tags.find(',')), 47)};
        if (s.name.empty() || !outside(s.url) || !called(s, name)) continue;
        (codec == "mp3" ? first : rest).push_back(std::move(s));
    }
    first.insert(first.end(), rest.begin(), rest.end());
    std::vector<Station> out;
    for (auto& s : first)
        if (out.size() < MostFound && std::none_of(out.begin(), out.end(), [&](const auto& o) { return same(o, s); })) out.push_back(std::move(s));
    return out;
}

}  // namespace ivx::radio
