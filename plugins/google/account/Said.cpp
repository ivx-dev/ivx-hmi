#include "Said.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <map>

namespace ivx::google {
namespace {

using Json = nlohmann::json;

std::string text(const Json& j, const char* key) {
    if (!j.is_object()) return {};
    const auto at = j.find(key);
    return at != j.end() && at->is_string() ? at->get<std::string>() : std::string();
}
bool yes(const Json& j, const char* key) {
    const auto at = j.find(key);
    return at != j.end() && at->is_boolean() && at->get<bool>();
}

std::string title(const Json& j, const char* key) {
    auto t = cut(text(j, key), 240);
    return t.empty() ? "(No title)" : t;  // Google's own word for one
}

// `items`, absent when there are none.
std::optional<std::vector<Json>> items(const std::string& body) {
    const auto j = Json::parse(body, nullptr, false);
    if (!j.is_object()) return {};
    const auto at = j.find("items");
    if (at == j.end()) return std::vector<Json>{};
    if (!at->is_array()) return {};
    std::vector<Json> out;
    for (const auto& one : *at)
        if (one.is_object()) out.push_back(one);
    return out;
}

std::optional<int64_t> day(const std::string& s, int more = 0) {
    std::tm t{};
    const char* end = strptime(s.c_str(), "%Y-%m-%d", &t);
    if (!end || *end) return {};
    t.tm_mday += more;
    t.tm_isdst = -1;
    return std::mktime(&t);
}

// RFC 3339, with Z or an offset.
std::optional<int64_t> moment(const std::string& s) {
    std::tm t{};
    const char* at = strptime(s.c_str(), "%Y-%m-%dT%H:%M:%S", &t);
    if (!at) return {};
    if (*at == '.')
        for (++at; *at >= '0' && *at <= '9';) ++at;
    int64_t off = 0;
    if (*at == '+' || *at == '-') {
        int h = 0, m = 0, n = 0;
        if (std::sscanf(at + 1, "%2d:%2d%n", &h, &m, &n) != 2 || n != 5 || at[6]) return {};
        off = (h * 3600 + m * 60) * (*at == '+' ? 1 : -1);
    } else if (std::string_view(at) != "Z") {
        return {};
    }
    return timegm(&t) - off;
}

}  // namespace

int64_t midnight(int64_t at, int days) {
    const std::time_t when = at;
    std::tm t{};
    localtime_r(&when, &t);
    t.tm_hour = t.tm_min = t.tm_sec = 0;
    t.tm_mday += days;
    t.tm_isdst = -1;
    return std::mktime(&t);
}

std::string utc(int64_t at) {
    const std::time_t when = at;
    std::tm t{};
    gmtime_r(&when, &t);
    char out[32];
    return {out, std::strftime(out, sizeof out, "%Y-%m-%dT%H:%M:%SZ", &t)};
}

std::string encode(std::string_view s) {
    std::string out;
    char hex[4];
    for (const char c : s) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') out += c;
        else std::snprintf(hex, sizeof hex, "%%%02X", (unsigned char)c), out += hex;
    }
    return out;
}

std::string cut(std::string s, size_t most) {
    const auto from = s.find_first_not_of(" \t\r\n");
    if (from == s.npos) return {};
    s.erase(0, from);
    if (s.size() > most) {
        while (most && (s[most] & 0xc0) == 0x80) --most;
        s.resize(most);
    }
    s.erase(s.find_last_not_of(" \t\r\n") + 1);
    return s;
}

std::string word(std::string_view s) {
    std::string out;
    for (const char c : s)
        if (out.size() < 40 && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) out += c;
    return out;
}

std::string code(std::string_view s) {
    static const char* const known[] = {
        // OAuth 2.0 (RFC 6749, 6750) and Google's own sign-in errors
        "invalid_request", "invalid_client", "invalid_grant", "unauthorized_client", "unsupported_grant_type", "invalid_scope",
        "access_denied", "unsupported_response_type", "server_error", "temporarily_unavailable", "invalid_token",
        "insufficient_scope", "org_internal", "admin_policy_enforced", "deleted_client", "disabled_client",
        // google.rpc.Code, as Google's APIs name them in error.status
        "CANCELLED", "UNKNOWN", "INVALID_ARGUMENT", "DEADLINE_EXCEEDED", "NOT_FOUND", "ALREADY_EXISTS", "PERMISSION_DENIED",
        "UNAUTHENTICATED", "RESOURCE_EXHAUSTED", "FAILED_PRECONDITION", "ABORTED", "OUT_OF_RANGE", "UNIMPLEMENTED", "INTERNAL",
        "UNAVAILABLE", "DATA_LOSS"};
    if (s.empty()) return {};
    for (const char* k : known)
        if (s == k) return k;
    return "unlisted";
}

std::optional<std::vector<Event>> events(const std::string& body) {
    const auto all = items(body);
    if (!all) return {};
    std::vector<Event> out;
    for (const auto& j : *all) {
        if (text(j, "status") == "cancelled") continue;
        const Json start = j.value("start", Json()), end = j.value("end", Json());
        Event e{.title = title(j, "summary"), .where = cut(text(j, "location"), 240)};
        std::optional<int64_t> from, to;
        if (const auto first = text(start, "date"); !first.empty()) {
            e.allDay = true;
            from = day(first);
            to = day(text(end, "date"));
            if (from && (!to || *to <= *from)) to = day(first, 1);
        } else {
            from = moment(text(start, "dateTime"));
            to = moment(text(end, "dateTime"));
            if (from && (!to || *to < *from)) to = from;
        }
        if (!from) continue;
        e.start = *from;
        e.end = *to;
        out.push_back(std::move(e));
    }
    std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.start < b.start; });
    return out;
}

std::optional<std::vector<List>> lists(const std::string& body) {
    const auto all = items(body);
    if (!all) return {};
    std::vector<List> out;
    for (const auto& j : *all)
        if (auto id = text(j, "id"); !id.empty()) out.push_back({std::move(id), title(j, "title")});
    return out;
}

std::optional<std::vector<Task>> tasks(const std::string& body) {
    const auto all = items(body);
    if (!all) return {};
    std::vector<const Json*> open;
    std::map<std::string, std::string> place;  // of those that may have others below them
    for (const auto& j : *all) {
        if (text(j, "id").empty() || yes(j, "deleted") || yes(j, "hidden") || text(j, "status") == "completed") continue;
        open.push_back(&j);
        if (text(j, "parent").empty()) place[text(j, "id")] = text(j, "position");
    }
    // Under its own when that one is open, else by itself.
    const auto key = [&](const Json& j) {
        const auto of = place.find(text(j, "parent"));
        return of != place.end() ? std::pair(of->second, "1" + text(j, "position")) : std::pair(text(j, "position"), std::string("0"));
    };
    std::stable_sort(open.begin(), open.end(), [&](const auto* a, const auto* b) { return key(*a) < key(*b); });
    std::vector<Task> out;
    for (const auto* j : open) {
        const auto due = text(*j, "due");  // a day, kept as its midnight in UTC
        out.push_back({title(*j, "title"), due.size() >= 10 && day(due.substr(0, 10)) ? due.substr(0, 10) : "", place.count(text(*j, "parent")) > 0});
    }
    return out;
}

}  // namespace ivx::google
