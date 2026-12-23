#pragma once

#include <cstddef>

// What a setting may be. config/settings.hh of a plugin says it of each field of its Settings
// message; plugins/generate makes that from the model, the one source of defaults and limits.
namespace ivx::plugin {

struct Number { double byDefault, least, most, step; };  // step 0: none in particular
struct Toggle { bool byDefault; };
struct Option { int number; const char* name; };
struct Choice { int byDefault; const Option* options; size_t count; };
struct Text { const char* byDefault; bool url; };  // url: empty, or http(s)

// each(message, f) calls f(key, field, Number|Toggle|Choice|Text) for each field, in the model's order.
template <class Message> struct SettingsOf;

}  // namespace ivx::plugin
