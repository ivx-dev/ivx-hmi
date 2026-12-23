#pragma once

#include "Get.h"
#include "News.h"

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace ivx::feeds {

// The hosts of these publishers: what plugin.yaml has to name.
std::vector<std::string> hosts(const std::vector<Publisher>& list);

// Reads a publisher's feed: what it is asked for, what came of it, the parsing too, on the thread of its Get.
class Fetch {
public:
    using Got = std::function<void(size_t, Fetched)>;  // called on that thread

    // `scheme` is another for tests alone.
    Fetch(std::vector<Publisher> list, Got got, const std::string& scheme = "https");

    void get(size_t publisher, bool anew);  // returns at once. anew: whole, also when it is what was last read

private:
    Fetched understood(size_t publisher, const net::Answer& a);

    const std::vector<Publisher> list_;
    const Got got_;
    std::mutex mutex_;
    std::map<size_t, std::string> etag_;  // of what was last read
    net::Get get_;                        // last: its thread ends before what it uses
};

}  // namespace ivx::feeds
