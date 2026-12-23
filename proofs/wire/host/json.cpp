#include "json.h"

#include <cstdint>

namespace json {
namespace {
constexpr int kDepth = 32;

struct Deaf { void operator()(std::string_view, size_t, const Value&) const {} };

struct Scan {
    std::string_view s;
    size_t i = 0;

    void space() { while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) ++i; }
    bool eat(char c) { if (i < s.size() && s[i] == c) { ++i; return true; } return false; }
    bool word(std::string_view w) { if (s.substr(i, w.size()) != w) return false; i += w.size(); return true; }
    bool digits() { const size_t from = i; while (i < s.size() && s[i] >= '0' && s[i] <= '9') ++i; return i > from; }
    static bool hex(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }

    bool string() {
        if (!eat('"')) return false;
        while (i < s.size()) {
            const unsigned char c = static_cast<unsigned char>(s[i++]);
            if (c == '"') return true;
            if (c < 0x20) return false;
            if (c != '\\') continue;
            if (i >= s.size()) return false;
            const char e = s[i++];
            if (e == 'u') {
                for (int k = 0; k < 4; ++k, ++i) if (i >= s.size() || !hex(s[i])) return false;
            } else if (std::string_view("\"\\/bfnrt").find(e) == std::string_view::npos) {
                return false;
            }
        }
        return false;
    }
    bool number() {
        eat('-');
        if (!eat('0') && !digits()) return false;
        if (eat('.') && !digits()) return false;
        if (eat('e') || eat('E')) { if (!eat('+')) eat('-'); if (!digits()) return false; }
        return true;
    }
    // Reads one value. each(key, index, value) is told of every member or element of the OUTERMOST container.
    template <class Each>
    std::optional<Value> value(int depth, Each&& each) {
        space();
        if (i >= s.size() || depth > kDepth) return {};
        const size_t from = i;
        const auto done = [&](Kind k) { return Value{k, s.substr(from, i - from)}; };
        switch (s[i]) {
        case '"': if (!string()) return {}; return done(Kind::String);
        case 't': if (!word("true")) return {}; return done(Kind::Bool);
        case 'f': if (!word("false")) return {}; return done(Kind::Bool);
        case 'n': if (!word("null")) return {}; return done(Kind::Null);
        case '{': case '[': {
            const bool object = s[i++] == '{';
            const char end = object ? '}' : ']';
            space();
            if (eat(end)) return done(object ? Kind::Object : Kind::Array);
            for (size_t n = 0;; ++n) {
                std::string_view key;
                if (object) {
                    space();
                    const size_t k = i;
                    if (!string()) return {};
                    key = s.substr(k, i - k);
                    space();
                    if (!eat(':')) return {};
                }
                const auto v = value(depth + 1, Deaf{});
                if (!v) return {};
                each(key, n, *v);
                space();
                if (eat(',')) continue;
                if (eat(end)) return done(object ? Kind::Object : Kind::Array);
                return {};
            }
        }
        default: if (!number()) return {}; return done(Kind::Number);
        }
    }
};

void utf8(std::string& out, uint32_t c) {
    if (c < 0x80) out += char(c);
    else if (c < 0x800) { out += char(0xc0 | c >> 6); out += char(0x80 | (c & 0x3f)); }
    else if (c < 0x10000) { out += char(0xe0 | c >> 12); out += char(0x80 | (c >> 6 & 0x3f)); out += char(0x80 | (c & 0x3f)); }
    else { out += char(0xf0 | c >> 18); out += char(0x80 | (c >> 12 & 0x3f)); out += char(0x80 | (c >> 6 & 0x3f)); out += char(0x80 | (c & 0x3f)); }
}
}

std::optional<Value> parse(std::string_view document) {
    Scan p{document};
    const auto v = p.value(0, Deaf{});
    p.space();
    return v && p.i == document.size() ? v : std::nullopt;
}

std::optional<Value> at(std::string_view document, std::string_view path) {
    auto v = parse(document);
    while (v && !path.empty()) {
        const size_t dot = path.find('.');
        const std::string_view name = path.substr(0, dot);
        path = dot == std::string_view::npos ? std::string_view() : path.substr(dot + 1);
        if (v->kind != Kind::Object && v->kind != Kind::Array) return {};
        std::optional<Value> found;
        Scan p{v->text};
        const bool object = v->kind == Kind::Object;
        p.value(0, [&](std::string_view key, size_t n, const Value& e) {
            if (object ? unquoted({Kind::String, key}) == name : std::to_string(n) == name) found = e;  // the last one wins
        });
        v = found;
    }
    return v;
}

std::optional<size_t> count(std::string_view document, std::string_view path) {
    const auto v = at(document, path);
    if (!v || (v->kind != Kind::Object && v->kind != Kind::Array)) return {};
    size_t n = 0;
    Scan p{v->text};
    p.value(0, [&](std::string_view, size_t, const Value&) { ++n; });
    return n;
}

std::optional<std::string> unquoted(const Value& string) {
    if (string.kind != Kind::String || string.text.size() < 2) return {};
    const std::string_view s = string.text.substr(1, string.text.size() - 2);
    std::string out;
    const auto four = [&](size_t at) { return uint32_t(std::stoul(std::string(s.substr(at, 4)), nullptr, 16)); };
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '\\') { out += s[i]; continue; }
        switch (const char e = s[++i]) {
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u': {
            uint32_t c = four(i + 1);
            i += 4;
            if (c >= 0xd800 && c < 0xdc00 && s.substr(i + 1, 2) == "\\u") {
                const uint32_t low = four(i + 3);
                if (low >= 0xdc00 && low < 0xe000) { c = 0x10000 + ((c - 0xd800) << 10) + (low - 0xdc00); i += 6; }
            }
            utf8(out, c >= 0xd800 && c < 0xe000 ? 0xfffd : c);  // half a pair is not a character
            break;
        }
        default: out += e;
        }
    }
    return out;
}
}
