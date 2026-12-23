#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ivx::feeds {

struct Story {
    std::string title;
    std::string summary;    // the publisher's first words on it; may be empty
    int64_t published = 0;  // seconds since 1970; 0: the feed does not say, or not in a way we read
};

// What a feed's text says. `ok` is false when it is no RSS or Atom, or broken: then there are no stories.
struct Parsed {
    bool ok = false;
    std::string problem;  // for the log
    std::vector<Story> stories;
};

constexpr size_t MaxStories = 30;   // of one feed; the rest is not read
constexpr size_t MaxTitle = 200;    // bytes
constexpr size_t MaxSummary = 400;  // bytes

// RSS 2.0, RSS 1.0 (RDF) and Atom. The text comes from a stranger: no entity of its own, every length bounded, and
// what comes out is plain text in valid UTF-8 with no mark-up and no control characters.
Parsed parse(std::string_view xml);

// Mark-up out, entities in, white space to single spaces, cut at a word. Of several paragraphs the first is taken.
std::string plain(std::string_view html, size_t max);

// "Wed, 23 Dec 2026 12:19:49 -0500" or "2026-12-23T21:26:51Z"; 0 when it is neither.
int64_t when(std::string_view text);

}  // namespace ivx::feeds
