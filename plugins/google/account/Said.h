// What Google's calendar and tasks say, read. Plain C++: no Theia, no network.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ivx::google {

struct Event {
    int64_t start = 0, end = 0;  // Unix s; all day: from the first day's midnight here to that after its last
    bool allDay = false;
    std::string title, where;
};
struct List { std::string id, title; };
struct Task {
    std::string title, due;  // YYYY-MM-DD, or empty
    bool under = false;      // the open one before it that is not `under`
};

// Nothing: it is not what we asked for.
std::optional<std::vector<Event>> events(const std::string& body);  // without the cancelled ones, by their starts
std::optional<std::vector<List>> lists(const std::string& body);
std::optional<std::vector<Task>> tasks(const std::string& body);    // the open ones, each below its own, in Google's order

int64_t midnight(int64_t at, int days = 0);  // of the car's zone, so many days on
std::string utc(int64_t at);                 // 2026-12-26T08:00:00Z
std::string encode(std::string_view text);   // for a query or a form
std::string cut(std::string text, size_t most);  // to so many bytes, never inside a letter, without the spaces around it
std::string word(std::string_view text);     // one word of Google's as it may be said: letters, digits and _, 40 at most
// Google's error word as its log may hold it: one of the codes Google documents (OAuth's errors, google.rpc's status
// names), else "unlisted". So whatever stands in that field (a token, an address, a code) is never written (bugs.md #14).
std::string code(std::string_view text);

}  // namespace ivx::google
