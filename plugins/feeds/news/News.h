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
    NoneOn,   // the person has switched every publisher off
};

struct Item {
    Story story;
    size_t publisher = 0;  // its place in the list
};
struct Source {
    Fetched::What last = Fetched::Unreachable;
    bool tried = false;
    int64_t read = 0;  // when it was last read well, by the wall clock; 0: never
    bool on = true;    // off: not asked, and nothing of it is kept
};
struct Asked {
    size_t top = 5;
    size_t each = 2;             // at most so many of one publisher; 0: no limit
    std::string publisher = {};  // an id or a name in the person's words; empty: all
    std::string words = {};      // only stories that mention all of them
};
// Of a story: the same wherever it stands and after a new start. No secret, and never two alike among the few hundred that are kept.
std::string keyOf(const std::string& publisher, const std::string& title);

class News {
public:
    static constexpr int64_t Again = 15 * 60'000;  // ms until a feed is read again
    static constexpr int64_t Retry = 30'000;       // after a failure that the server said; doubled each time, up to Again
    // A feed whose server did not answer at all (no network, no name, not in time): 1 s doubling to a minute, with jitter
    // (common/net/Backoff.h), and at once when the network changes (netChanged).
    static constexpr int64_t Refused = 60 * 60'000;  // after a server's no: it is not asked again and again
    static constexpr int64_t Held = 60 * 60'000;   // without a good reading since: its stories are given up
    static constexpr int64_t Kept = 48 * 3600;     // s: an older story is no news
    static constexpr int64_t Ahead = 600;          // s: a date further in the future than this is none

    using Clock = std::function<int64_t()>;
    // `ms` never goes back; `wall` is seconds since 1970. `told`: every change.
    // `fetch` returns at once; got() follows. Its second word: nothing is held, so "not changed" would be no answer.
    News(Clock ms, Clock wall, std::function<void(size_t, bool)> fetch, std::function<void()> told,
         std::vector<Publisher> list = publishers());

    void tick();  // once a second
    void netChanged();  // the network changed: a feed whose server was not reached is read at once
    void got(size_t publisher, Fetched what);
    void choose(const std::vector<bool>& on);  // which publishers, in the list's order

    uint64_t revision() const { return revision_; }  // rises with every change since this start
    Phase phase() const;
    const std::vector<Publisher>& list() const { return list_; }
    const Source& source(size_t i) const { return feeds_[i].source; }

    // Newest first. Nothing when the publisher asked for is not on the list, or switched off.
    std::optional<std::vector<Item>> stories(const Asked& asked) const;
    std::optional<Item> story(const std::string& key) const;  // nothing: it is no more, or its publisher is switched off
    int64_t minutes(const Story& s) const;  // since it was published; -1: not known

private:
    struct Feed {
        Source source;
        std::vector<Story> stories;
        int64_t due = 0, wait = 0, good = 0;  // good: when it was last read well
        int unreached = 0;                    // tries in a row that had no answer at all
        bool asked = false, stale = false;  // stale: what comes was asked for before a change of the choice
    };

    Clock ms_, wall_;
    void change();

    std::function<void(size_t, bool)> fetch_;
    std::function<void()> told_;
    std::vector<Publisher> list_;
    std::vector<Feed> feeds_;
    uint64_t revision_ = 1;
};

}  // namespace ivx::feeds
