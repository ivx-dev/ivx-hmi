#pragma once

#include "Story.h"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The news of a fixed list of publishers: when each is read again, what is kept, and which stories are given out.
// It knows no Theia and no network, and nothing here waits. All calls come from one thread.
namespace ivx::feeds {

struct Publisher {
    std::string id, name, url;
};
// The list. Every host in it stands in plugin.yaml under `hosts:` as well.
const std::vector<Publisher>& publishers();

// What came of reading one feed.
struct Fetched {
    enum What { New, NotChanged, Unreachable, Refused, NotAFeed } what = Unreachable;
    std::vector<Story> stories = {};  // with New
    std::string problem = {};         // for the log; no address in it
};

enum class Phase {
    Loading,  // no publisher has been read or has failed for good yet
    Ready,    // there are stories, or the feeds that were read have none
    Offline,  // the last try failed for all of them; the stories there are may be old
};

struct Item {
    Story story;
    size_t publisher = 0;  // its place in the list
};
struct Source {
    Fetched::What last = Fetched::Unreachable;
    bool tried = false;
    int64_t read = 0;  // when it was last read well, by the wall clock; 0: never
};
struct Asked {
    size_t top = 5;
    size_t each = 2;             // at most so many of one publisher; 0: no limit
    std::string publisher = {};  // an id or a name in the person's words; empty: all
    std::string words = {};      // only stories that mention all of them
};

class News {
public:
    static constexpr int64_t Again = 15 * 60'000;  // ms until a feed is read again
    static constexpr int64_t Retry = 30'000;       // after a failure; doubled each time, up to Again
    static constexpr int64_t Refused = 60 * 60'000;  // after a server's no: it is not asked again and again
    static constexpr int64_t Kept = 48 * 3600;     // s: an older story is no news
    static constexpr int64_t Ahead = 600;          // s: a date further in the future than this is none

    using Clock = std::function<int64_t()>;
    // `ms` never goes back; `wall` is seconds since 1970. `fetch` returns at once; got() follows. `told`: every change.
    News(Clock ms, Clock wall, std::function<void(size_t)> fetch, std::function<void()> told,
         std::vector<Publisher> list = publishers());

    void tick();  // once a second
    void got(size_t publisher, Fetched what);

    uint64_t revision() const { return revision_; }  // rises with every change since this start
    Phase phase() const;
    const std::vector<Publisher>& list() const { return list_; }
    const Source& source(size_t i) const { return feeds_[i].source; }

    // Newest first. Nothing when the publisher asked for is not on the list.
    std::optional<std::vector<Item>> stories(const Asked& asked) const;
    int64_t minutes(const Story& s) const;  // since it was published; -1: not known

private:
    struct Feed {
        Source source;
        std::vector<Story> stories;
        int64_t due = 0, wait = 0;
        bool asked = false;
    };

    Clock ms_, wall_;
    std::function<void(size_t)> fetch_;
    std::function<void()> told_;
    std::vector<Publisher> list_;
    std::vector<Feed> feeds_;
    uint64_t revision_ = 1;
};

}  // namespace ivx::feeds
