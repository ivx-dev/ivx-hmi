// What the node holds. The account itself is //account, which knows no Theia.
#pragma once

#include "Account.h"
#include "Attach.h"
#include "net/Get.h"
#include "net/NetWatch.h"

#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

namespace system_google {

struct GooglePluginState {
    std::string start;
    uint64_t revision = 1;
    ivx::google::Account account;
    std::string file;            // the sign-in, as Nina's setup writes it
    bool unreadable = false;     // it is there and cannot be opened: said once
    std::string told;            // what the last state said, but for its stamp
    std::unique_ptr<ivx::plugin::Attach> attach;

    // What Google says, from the reader's thread to the node's.
    std::string from;            // empty, or a test's own server
    std::mutex mutex;
    std::deque<std::pair<uint64_t, ivx::net::Answer>> came;
    std::string logged;          // the last failure as the log said it; empty: none since Google last answered
    ivx::net::NetWatch net;      // asks Google at once when the network changes, if it was not reached
    std::unique_ptr<ivx::net::Get> get;  // last: its thread ends before what it writes to
};

}  // namespace system_google
