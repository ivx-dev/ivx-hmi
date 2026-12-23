// A module's JSON into a message of the model, by the names the model gives its fields: nanopb writes them into the
// generated header (<Message>_FIELDLIST), so nothing here is written per plugin. A member the model does not have is
// passed over; a member of the wrong kind, or over its bound, is refused, never cut.
#pragma once
#include "json.h"

#include <charconv>
#include <cstring>

namespace typed {
inline bool member(std::string_view doc, const char* name, bool& to) {
    const auto v = json::at(doc, name);
    if (!v) return true;
    to = v->text == "true";
    return v->kind == json::Kind::Bool;
}
template <class N> std::enable_if_t<std::is_integral_v<N>, bool> member(std::string_view doc, const char* name, N& to) {
    const auto v = json::at(doc, name);
    if (!v) return true;
    const auto r = std::from_chars(v->text.data(), v->text.data() + v->text.size(), to);
    return v->kind == json::Kind::Number && r.ec == std::errc() && r.ptr == v->text.data() + v->text.size();
}
template <size_t N> bool member(std::string_view doc, const char* name, char (&to)[N]) {
    const auto v = json::at(doc, name);
    if (!v) return true;
    const auto s = json::unquoted(*v);
    if (!s || s->size() >= N || s->find('\0') != s->npos) return false;
    std::memcpy(to, s->c_str(), s->size() + 1);
    return true;
}
template <class T, size_t N, class Count> bool members(std::string_view doc, const char* name, T (&to)[N], Count& count) {
    const auto n = json::count(doc, name);
    if (!n) return !json::at(doc, name);
    if (*n > N) return false;
    for (size_t i = 0; i < *n; ++i)
        if (!fill(json::at(doc, std::string(name) + '.' + std::to_string(i))->text, to[i])) return false;
    count = Count(*n);
    return true;
}
}
#define TYPED_SINGULAR(m, name) ok = ok && typed::member(doc, #name, (m).name);
#define TYPED_OPTIONAL(m, name) ok = ok && typed::member(doc, #name, (m).name); (m).has_##name = true;
#define TYPED_REPEATED(m, name) ok = ok && typed::members(doc, #name, (m).name, (m).name##_count);
#define TYPED_FIELD(m, allocation, rule, kind, name, tag) TYPED_##rule(m, name)
#define TYPED_MESSAGE(M) inline bool fill(std::string_view doc, M& m) { bool ok = true; M##_FIELDLIST(TYPED_FIELD, m) return ok; }
