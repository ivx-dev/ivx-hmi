#include "NetWatch.h"

#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <string>

namespace ivx::net {

NetWatch::NetWatch() {
    fd_ = ::socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC | SOCK_NONBLOCK, NETLINK_ROUTE);
    if (fd_ < 0) {
        error_ = errno;
        return;
    }
    sockaddr_nl at{};
    at.nl_family = AF_NETLINK;
    at.nl_groups = RTMGRP_LINK | RTMGRP_IPV4_IFADDR | RTMGRP_IPV6_IFADDR | RTMGRP_IPV4_ROUTE | RTMGRP_IPV6_ROUTE;
    if (::bind(fd_, reinterpret_cast<sockaddr*>(&at), sizeof at) != 0) {
        error_ = errno;
        ::close(fd_);
        fd_ = -1;
    }
}

std::string NetWatch::why() const {
    if (fd_ >= 0) return {};
    return std::string("no network watch: ") + std::strerror(error_) + "; retries by time only";
}

NetWatch::~NetWatch() {
    if (fd_ >= 0) ::close(fd_);
}

bool NetWatch::changed() {
    if (fd_ < 0) return false;
    bool any = false;
    char buf[16384];
    for (;;) {
        const ssize_t n = ::recv(fd_, buf, sizeof buf, 0);
        if (n > 0) {
            any = true;
            continue;
        }
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && errno == ENOBUFS) {  // more came than the socket holds: it changed all the same
            any = true;
            continue;
        }
        return any;  // EAGAIN: nothing more now
    }
}

}  // namespace ivx::net
