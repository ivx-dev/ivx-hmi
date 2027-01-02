#pragma once
// For the tests: a dial whose USB is a pty, with the firmware's own logic (firmware/dial/Dial.h) and a clock of its own.
#include "dials/firmware/dial/Dial.h"

#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <new>
#include <poll.h>
#include <string>
#include <unistd.h>
#include <utility>

namespace ivx::dial {

class PtyDial {
public:
    // link: the name that udev would give the port.
    PtyDial(std::string name, std::string link, uint32_t ms) : name_(std::move(name)), link_(std::move(link)), dial("0.1.0", name_) { plug(ms); }
    ~PtyDial() { unplug(); }
    PtyDial(const PtyDial&) = delete;
    PtyDial& operator=(const PtyDial&) = delete;

    void plug(uint32_t ms) {
        unplug();
        start(ms);
        fd_ = ::posix_openpt(O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
        if (fd_ < 0 || ::grantpt(fd_) || ::unlockpt(fd_)) std::abort();
        std::filesystem::create_symlink(::ptsname(fd_), link_);
    }
    void unplug() {
        if (fd_ < 0) return;
        std::filesystem::remove(link_);
        ::close(std::exchange(fd_, -1));
    }
    // The board starts anew, its clock too; its USB stays.
    void start(uint32_t ms) {
        dial.~Dial();
        new (&dial) Dial("0.1.0", name_);
        back_ = ms;
    }

    uint32_t clock(int64_t now) const { return uint32_t(now) - back_; }
    void moved(Kind kind, int64_t now) { dial.moved(kind, clock(now)); }

    // What its firmware does every 2 ms.
    void run(int64_t now) {
        if (fd_ < 0) return;
        char c[256];
        for (ssize_t n; (n = ::read(fd_, c, sizeof c)) > 0;)
            for (ssize_t i = 0; i < n; ++i) {
                heard += c[i];
                dial.hear(c[i], clock(now));
            }
        pollfd reads{fd_, POLLOUT, 0};
        if (::poll(&reads, 1, 0) != 1 || reads.revents & POLLHUP) return;  // nobody has the port open
        for (std::string line; !(line = dial.say(clock(now))).empty();) write(line);
    }
    void write(const std::string& s) {
        if (::write(fd_, s.data(), s.size()) != ssize_t(s.size())) std::abort();
    }

private:
    const std::string name_, link_;
    int fd_ = -1;
    uint32_t back_ = 0;

public:
    Dial dial;
    std::string heard;  // all that the unit has told it
};

}  // namespace ivx::dial
