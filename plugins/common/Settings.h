#pragma once

#include "Kept.h"
#include "SettingsFields.h"

#include <charconv>
#include <map>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace ivx::plugin {

// The file: settings in the folder `state`, a line `key=value` each.
class SettingsFile {
public:
    explicit SettingsFile(const std::string& plugin) : file_(folder(Folder::State, plugin) + "/settings") {}
    // What was stored. A file that is none is set aside as settings.unreadable, and said.
    std::map<std::string, std::string> read(std::vector<std::string>& said);
    bool write(const std::string& lines);  // whole or not at all, also when the power goes

private:
    const std::string file_;
};

namespace settings {

bool isText(std::string_view s, bool url);  // no control characters; url: empty or http(s)://host...

template <class T> bool fits(const T& v, const Number& k) { return v >= T(k.least) && v <= T(k.most); }
inline bool fits(bool, const Toggle&) { return true; }
template <class T> bool fits(const T& v, const Choice& k) {
    for (size_t i = 0; i < k.count; ++i)
        if (k.options[i].number == int(v)) return true;
    return false;
}
template <size_t N> bool fits(const char (&v)[N], const Text& k) { return isText(v, k.url); }

template <class T> void reset(T& v, const Number& k) { v = T(k.byDefault); }
inline void reset(bool& v, const Toggle& k) { v = k.byDefault; }
template <class T> void reset(T& v, const Choice& k) { v = T(k.byDefault); }
template <size_t N> bool put(char (&v)[N], std::string_view from) {
    if (from.size() >= N) return false;
    v[from.copy(v, N - 1)] = '\0';
    return true;
}
template <size_t N> void reset(char (&v)[N], const Text& k) { put(v, k.byDefault); }

template <class T> std::string text(const T& v, const Number&) {
    char out[64];
    return {out, std::to_chars(out, out + sizeof out, v).ptr};
}
inline std::string text(bool v, const Toggle&) { return v ? "true" : "false"; }
template <class T> std::string text(const T& v, const Choice& k) {  // by name: a number may mean another one day
    for (size_t i = 0; i < k.count; ++i)
        if (k.options[i].number == int(v)) return k.options[i].name;
    return {};
}
template <size_t N> std::string text(const char (&v)[N], const Text&) { return v; }

template <class T> bool parse(T& v, const Number&, const std::string& s) {
    const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), v);
    return error == std::errc() && end == s.data() + s.size();
}
inline bool parse(bool& v, const Toggle&, const std::string& s) { return (v = s == "true") || s == "false"; }
template <class T> bool parse(T& v, const Choice& k, const std::string& s) {
    for (size_t i = 0; i < k.count; ++i)
        if (s == k.options[i].name) return v = T(k.options[i].number), true;
    return false;
}
template <size_t N> bool parse(char (&v)[N], const Text&, const std::string& s) { return put(v, s); }

}  // namespace settings

// The settings of a plugin, kept by its process in its folder `state`: what a person set stays
// through a restart and an update. `Message` is the model's Settings message. A stored value that
// does not fit any more goes back to its default, alone.
template <class Message> class Settings {
public:
    enum class Set { Done, Wrong, NotKept };  // Wrong: `wrong()` says which key. Only Done changes anything

    explicit Settings(const std::string& plugin) : file_(plugin) {
        const auto stored = file_.read(said_);
        SettingsOf<Message>::each(now_, [&](const char* key, auto& value, const auto& kind) {
            const auto was = stored.find(key);
            if (was != stored.end() && settings::parse(value, kind, was->second) && settings::fits(value, kind)) return;
            settings::reset(value, kind);
            if (was == stored.end()) return;
            back_.push_back(key);
            said_.push_back("setting " + back_.back() + " is back to its default: what was stored does not fit any more");
        });
    }

    const Message& now() const { return now_; }
    const std::vector<std::string>& setBack() const { return back_; }  // until the next set()
    const std::vector<std::string>& said() const { return said_; }     // for the log, at the start
    const std::string& wrong() const { return wrong_; }

    Set set(const Message& next) {
        std::string lines;
        wrong_.clear();
        SettingsOf<Message>::each(next, [&](const char* key, const auto& value, const auto& kind) {
            if (!settings::fits(value, kind) && wrong_.empty()) wrong_ = key;
            lines += std::string(key) + "=" + settings::text(value, kind) + "\n";
        });
        if (!wrong_.empty()) return Set::Wrong;
        if (!file_.write(lines)) return Set::NotKept;
        now_ = next;
        back_.clear();
        return Set::Done;
    }

    // Into the model's answer: its fields `settings` and `set_back`.
    template <class Now> void tell(Now& m) const {
        m.has_settings = true;
        m.settings = now_;
        m.set_back_count = 0;
        for (const auto& key : back_)
            if (m.set_back_count < std::size(m.set_back)) settings::put(m.set_back[m.set_back_count++], key);
    }

private:
    SettingsFile file_;
    Message now_{};
    std::vector<std::string> back_, said_;
    std::string wrong_;
};

}  // namespace ivx::plugin
