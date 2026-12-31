// What the node holds. What it does with the news is //news, which knows no Theia.
#pragma once

#include "Attach.h"
#include "Fetch.h"
#include "Intents.h"
#include "News.h"
#include "net/NetWatch.h"
#include "Settings.h"
#include "settings.hh"

#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace system_feeds {

using FeedsSettings = system_feeds_FeedsSettings;

struct FeedsPluginState {
    std::string start;
    std::unique_ptr<ivx::plugin::Settings<FeedsSettings>> settings;
    std::unique_ptr<ivx::feeds::News> news;
    std::unique_ptr<ivx::plugin::Attach> core, nina;  // one each: neither waits for the other
    std::unique_ptr<ivx::plugin::Intents> intents;    // what the person asks of Nina here
    uint64_t asks = 0;                                // its changes: the page's revision has them too

    // What was read, from the thread that reads to the node's.
    std::mutex mutex;
    std::deque<std::pair<size_t, ivx::feeds::Fetched>> came;
    std::vector<std::string> logged;  // each publisher's last problem, as the log said it; empty: read well
    ivx::net::NetWatch net;           // a publisher that was not reached is asked at once when the network changes
    std::unique_ptr<ivx::feeds::Fetch> fetch;  // last: its thread ends before what it writes to
};

}  // namespace system_feeds
