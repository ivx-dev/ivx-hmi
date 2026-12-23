// What the node holds. What it does with the news is //news, which knows no Theia.
#pragma once

#include "Attach.h"
#include "Fetch.h"
#include "News.h"

#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

namespace system_feeds {

struct FeedsPluginState {
    std::string start;
    std::unique_ptr<ivx::feeds::News> news;
    std::unique_ptr<ivx::plugin::Attach> core, nina;  // one each: neither waits for the other

    // What was read, from the thread that reads to the node's.
    std::mutex mutex;
    std::deque<std::pair<size_t, ivx::feeds::Fetched>> came;
    std::unique_ptr<ivx::feeds::Fetch> fetch;  // last: its thread ends before what it writes to
};

}  // namespace system_feeds
