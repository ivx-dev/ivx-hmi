// The little JSON the host needs: a value at a path in a document it doesn't trust. It copies nothing and builds no
// tree; the depth is bounded. What it takes for valid is RFC 8259's grammar, checked over the whole document.
#pragma once
#include <optional>
#include <string>
#include <string_view>

namespace json {
enum class Kind { String, Number, Bool, Null, Array, Object };
struct Value {
    Kind kind;
    std::string_view text;  // as it stands in the document, a string with its quotes
};
std::optional<Value> parse(std::string_view document);                            // the whole document, or nothing
std::optional<Value> at(std::string_view document, std::string_view path);        // `a.b.3.c`, "" is the document
std::optional<size_t> count(std::string_view document, std::string_view path);    // of an array or an object
std::optional<std::string> unquoted(const Value& string);                         // its escapes decoded, UTF-8
}
