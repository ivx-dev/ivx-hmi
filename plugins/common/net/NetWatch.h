#pragma once

#include <string>

namespace ivx::net {

// Whether this machine's network changed: a link, an address or a route that came or went, as the kernel tells it on
// a netlink socket of its own. Nothing is polled and nothing of the messages is read but that they came. A plugin asks
// changed() on its tick and, when it says so, asks at once a service that had not answered (Backoff.h).
// Where the kernel does not open the socket (a sandbox) it is never changed: the waits of Backoff.h still hold, and
// why() says so, for the plugin to log once at its start. A plugin with a watch declares the address family netlink
// (plugin.yaml `system.address_families`), or its unit refuses the socket.
class NetWatch {
public:
    NetWatch();
    ~NetWatch();
    NetWatch(const NetWatch&) = delete;
    NetWatch& operator=(const NetWatch&) = delete;

    bool watching() const { return fd_ >= 0; }
    // Empty while it watches; else one line for the log: "no network watch: REASON; retries by time only".
    std::string why() const;
    // True when anything changed since the last call; it never waits.
    bool changed();

private:
    int fd_ = -1;
    int error_ = 0;  // errno of the socket or bind that failed
};

}  // namespace ivx::net
