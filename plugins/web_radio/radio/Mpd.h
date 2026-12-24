#pragma once

#include "Radio.h"

#include <atomic>
#include <deque>
#include <functional>
#include <mutex>
#include <set>
#include <string>
#include <thread>

namespace ivx::radio {

// The player: a Music Player Daemon on its Unix socket, by its text protocol.
// One connection on a thread of its own, so nobody who asks ever waits for mpd.
//
// mpd answers a connection's commands in order. Whatever is sent is written at
// once, behind what mpd is still busy with (it can take seconds to open a
// station), and the answer is told apart by its place in the line.
//
// The queue of mpd is the radio's alone: playing clears it.
class Mpd : public Player {
public:
    // `heard` is called on this object's thread.
    Mpd(std::string socket, std::function<void(const Reading&)> heard);
    ~Mpd() override;  // what was asked before is still written, for a moment

    Taken play(const std::string& url, uint64_t start) override;
    void read(uint64_t start) override;
    void stop() override;

    // The endings of the files it has a decoder for ("mp3", "ogg"), as it said when it was last connected; empty before that.
    std::set<std::string> plays();

private:
    enum class Kind { Play, Stop, Status, Ping, Decoders };
    struct Order {
        Kind kind;
        uint64_t start = 0;
        std::string text;
    };
    enum class Link { Trying, Up, Down };

    void order(Order o);
    void run();
    void serve(int fd);
    bool line(const std::string& l);
    void finished(bool refused, const std::string& l);

    const std::string path_;
    const std::function<void(const Reading&)> heard_;
    int wake_ = -1;
    std::mutex mutex_;
    std::deque<Order> orders_;  // not written yet
    bool closing_ = false;
    std::set<std::string> plays_;
    std::atomic<Link> link_ = Link::Trying;

    // Only on the thread:
    std::deque<Order> owed_;    // written, not answered
    bool greeted_ = false;
    uint64_t begun_ = 0;        // the last start that went over this connection
    Reading reading_;
    std::set<std::string> endings_;
    std::thread thread_;
};

// An argument of mpd's protocol, or none when it cannot be one: a line's end in
// it would be a second command.
std::optional<std::string> quoted(const std::string& s);

}  // namespace ivx::radio
