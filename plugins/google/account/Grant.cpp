#include "Grant.h"

#include <nlohmann/json.hpp>

#include <algorithm>

namespace ivx::google {

bool Grant::allows(const std::string& scope) const {
    return scopes.empty() || std::any_of(scopes.begin(), scopes.end(), [&](const auto& s) { return s.rfind(scope, 0) == 0; });
}

std::optional<Grant> grant(const std::string& text) {
    const auto j = nlohmann::json::parse(text, nullptr, false);
    if (!j.is_object()) return {};
    const auto word = [&](const char* key) {
        const auto at = j.find(key);
        return at != j.end() && at->is_string() ? at->get<std::string>() : std::string();
    };
    Grant g{word("client_id"), word("client_secret"), word("refresh_token"), {}, word("quota_project")};
    if (g.client.empty() || g.refresh.empty()) return {};
    // It becomes a header: a line's end in it would be another one.
    if (std::any_of(g.project.begin(), g.project.end(), [](char c) { return c <= ' ' || c > '~'; })) g.project.clear();
    if (const auto at = j.find("scopes"); at != j.end() && at->is_array())
        for (const auto& s : *at)
            if (s.is_string()) g.scopes.push_back(s.get<std::string>());
    return g;
}

bool chosen(const std::string& text, const std::string& service) {
    const auto j = nlohmann::json::parse(text, nullptr, false);
    if (!j.is_object()) return true;
    const auto all = j.find("services");
    return all == j.end() || !all->is_array() || std::find(all->begin(), all->end(), service) != all->end();
}

}  // namespace ivx::google
