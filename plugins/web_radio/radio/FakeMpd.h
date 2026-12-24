#pragma once

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <mutex>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>

// mpd as the radio sees it. `hung`: it takes commands and answers later, in order.
class FakeMpd {
public:
    explicit FakeMpd(std::string path, std::string greeting = "OK MPD 0.24.0\n")
        : path_(std::move(path)), greeting_(std::move(greeting)) {
        listener_ = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        sockaddr_un a{};
        a.sun_family = AF_UNIX;
        path_.copy(a.sun_path, sizeof a.sun_path - 1);
        ::unlink(path_.c_str());
        if (!(::bind(listener_, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0 && ::listen(listener_, 4) == 0)) std::abort();
        thread_ = std::thread([this] { run(); });
    }
    ~FakeMpd() {
        gone_ = true;
        thread_.join();
        ::close(listener_);
        ::unlink(path_.c_str());
    }
    std::string heard() {
        const std::lock_guard lock(mutex_);
        return heard_;
    }
    void forget() {
        const std::lock_guard lock(mutex_);
        heard_.clear();
    }
    std::atomic<bool> hung = false, cut = false, refuse = false, forbid = false, playing = false;
    std::atomic<int> connections = 0;

private:
    void run() {
        while (!gone_) {
            pollfd p{listener_, POLLIN, 0};
            if (::poll(&p, 1, 5) != 1) continue;
            const int fd = ::accept(listener_, nullptr, nullptr);
            ++connections;
            (void)!::send(fd, greeting_.data(), greeting_.size(), MSG_NOSIGNAL);
            talk(fd);
            ::close(fd);
        }
    }
    void talk(int fd) {
        std::string in, answer;
        while (!gone_ && !cut.exchange(false)) {
            if (!hung && !answer.empty()) {
                // In two pieces: a line may arrive in halves.
                const auto half = answer.size() / 2;
                (void)!::send(fd, answer.data(), half, MSG_NOSIGNAL);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                (void)!::send(fd, answer.data() + half, answer.size() - half, MSG_NOSIGNAL);
                answer.clear();
            }
            pollfd p{fd, POLLIN, 0};
            if (::poll(&p, 1, 2) != 1) continue;
            char b[4096];
            const auto n = ::read(fd, b, sizeof b);
            if (n <= 0) return;
            in.append(b, size_t(n));
            for (size_t end; (end = in.find('\n')) != in.npos; in.erase(0, end + 1)) answer += does(in.substr(0, end));
        }
    }
    std::string does(const std::string& c) {
        const std::lock_guard lock(mutex_);
        if (c == "command_list_begin") {
            status_ = decoders_ = false;
            ack_.clear();
            return {};
        }
        if (c == "command_list_end")
            return !ack_.empty() ? ack_
                   : decoders_   ? "plugin: mpg123\nsuffix: mp3\nmime_type: audio/mpeg\nplugin: vorbis\nsuffix: ogg\nsuffix: oga\nOK\n"
                   : !status_    ? "OK\n"
                   : playing     ? "volume: 100\nstate: play\nelapsed: " + std::to_string(++elapsed_) + ".5\nbitrate: 128\naudio: 44100:f:2\nOK\n"
                                 : "state: stop\nOK\n";
        if (c == "decoders") {  // asked once of every connection, and nothing the radio does
            decoders_ = true;
            return {};
        }
        heard_ += (heard_.empty() ? "" : "|") + c;
        if (c == "status") status_ = true;
        if (c == "stop") playing = false;
        if (c == "play 0") playing = true;
        if (c.rfind("add ", 0) == 0 && (refuse || forbid)) ack_ = forbid ? "ACK [4@2] {add} no permission\n" : "ACK [50@2] {add} no such\n";
        return {};
    }

    const std::string path_, greeting_;
    int listener_;
    std::atomic<bool> gone_ = false;
    std::mutex mutex_;
    std::string heard_, ack_;
    bool status_ = false, decoders_ = false;
    int elapsed_ = 0;
    std::thread thread_;
};
