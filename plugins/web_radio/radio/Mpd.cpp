#include "Mpd.h"

#include <cerrno>
#include <charconv>
#include <chrono>
#include <cstring>
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <utility>

namespace ivx::radio {

namespace {

using Steady = std::chrono::steady_clock;
using std::chrono::milliseconds;

constexpr auto Greeting = milliseconds(800);  // to take the connection and say who it is
constexpr auto Again = milliseconds(1000);    // between two tries to connect
constexpr auto Idle = milliseconds(20000);    // mpd closes a connection silent for 60 s
constexpr auto Farewell = milliseconds(300);  // for the last orders when this ends
constexpr size_t MostOwed = 8;                // more unanswered than this: a new connection
constexpr size_t LongestLine = 64 * 1024;

int connectTo(const std::string& path) {
    sockaddr_un to{};
    to.sun_family = AF_UNIX;
    if (path.size() >= sizeof to.sun_path) return -1;
    std::memcpy(to.sun_path, path.data(), path.size());
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd >= 0 && ::connect(fd, reinterpret_cast<const sockaddr*>(&to), sizeof to) != 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

std::string list(const std::string& commands) { return "command_list_begin\n" + commands + "command_list_end\n"; }

}  // namespace

std::optional<std::string> quoted(const std::string& s) {
    std::string out = "\"";
    for (const char c : s) {
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f) return std::nullopt;
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + '"';
}

Mpd::Mpd(std::string socket, std::function<void(const Reading&)> heard)
    : path_(std::move(socket)), heard_(std::move(heard)), wake_(::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC)) {
    thread_ = std::thread([this] { run(); });
}

Mpd::~Mpd() {
    {
        const std::lock_guard lock(mutex_);
        closing_ = true;
    }
    ::eventfd_write(wake_, 1);
    thread_.join();
    ::close(wake_);
}

Player::Taken Mpd::play(const std::string& url, uint64_t start) {
    const auto address = quoted(url);
    if (!address) return BadAddress;
    if (link_ == Link::Down) return NotReachable;
    order({Kind::Play, start, list("clearerror\nclear\nadd " + *address + "\nplay 0\n")});
    return Sent;
}

void Mpd::read(uint64_t start) { order({Kind::Status, start, list("status\n")}); }

void Mpd::stop() { order({Kind::Stop, 0, list("stop\n")}); }

std::set<std::string> Mpd::plays() {
    const std::lock_guard lock(mutex_);
    return plays_;
}

void Mpd::order(Order o) {
    {
        const std::lock_guard lock(mutex_);
        orders_.push_back(std::move(o));
    }
    ::eventfd_write(wake_, 1);
}

void Mpd::run() {
    for (;;) {
        const auto from = Steady::now();
        if (const int fd = connectTo(path_); fd >= 0) {
            serve(fd);
            ::close(fd);
        }
        const bool was = std::exchange(greeted_, false);
        uint64_t start = 0;
        bool stopped = false;
        {
            const std::lock_guard lock(mutex_);
            if (closing_) return;
            // It was there: again at once, and only then is it gone.
            if (was && Steady::now() - from > Again) continue;
            link_ = Link::Down;
            // Who waits for an answer is told. A stop is kept: mpd may come back playing.
            for (auto* waiting : {&owed_, &orders_})
                for (const auto& o : *waiting)
                    if (o.kind != Kind::Ping && o.kind != Kind::Decoders) {
                        start = o.start;  // after a stop, nobody (0)
                        stopped = o.kind == Kind::Stop;
                    }
            orders_.clear();
            if (stopped || start) orders_.push_back({Kind::Stop, 0, list("stop\n")});
        }
        owed_.clear();
        if (start) heard_({Reading::NotReachable, start});
        pollfd p{wake_, POLLIN, 0};
        ::poll(&p, 1, int(Again.count()));
        eventfd_t ignored;
        ::eventfd_read(wake_, &ignored);
    }
}

// One connection, from its greeting to its end.
void Mpd::serve(int fd) {
    std::string in, out;
    auto until = Steady::now() + Greeting;  // of the greeting; then of the silence
    std::optional<Steady::time_point> farewell;
    {
        // What the connection before this one left without an answer is said again: the
        // last stop and the last question. Not a start: that station may be what ended it.
        const std::lock_guard lock(mutex_);
        bool stop = false, status = false;
        for (; !owed_.empty(); owed_.pop_back()) {
            const auto kind = owed_.back().kind;
            bool* said = kind == Kind::Stop ? &stop : kind == Kind::Status ? &status : nullptr;
            if (said && !std::exchange(*said, true)) orders_.push_front(owed_.back());
        }
    }
    begun_ = 0;
    reading_ = {};
    for (;;) {
        bool closing;
        {
            const std::lock_guard lock(mutex_);
            closing = closing_;
            if (greeted_)
                for (; !orders_.empty(); orders_.pop_front()) {
                    out += orders_.front().text;
                    owed_.push_back(std::move(orders_.front()));
                }
        }
        if (closing && !farewell) farewell = Steady::now() + Farewell;
        if (closing && (Steady::now() >= *farewell || (greeted_ && owed_.empty()))) return;
        if (owed_.size() > MostOwed) return;

        while (!out.empty()) {
            const auto n = ::send(fd, out.data(), out.size(), MSG_NOSIGNAL);
            if (n > 0) out.erase(0, size_t(n));
            else if (errno == EAGAIN) break;
            else if (errno != EINTR) return;
        }

        auto next = farewell ? std::min(until, *farewell) : until;
        const auto wait = std::chrono::ceil<milliseconds>(next - Steady::now()).count();
        pollfd p[] = {{fd, short(POLLIN | (out.empty() ? 0 : POLLOUT)), 0}, {wake_, POLLIN, 0}};
        ::poll(p, 2, wait > 0 ? int(wait) : 0);
        eventfd_t ignored;
        ::eventfd_read(wake_, &ignored);

        char buffer[4096];
        const auto n = ::recv(fd, buffer, sizeof buffer, 0);
        if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR)) return;
        if (n > 0) in.append(buffer, size_t(n));
        for (size_t end; (end = in.find('\n')) != in.npos; in.erase(0, end + 1)) {
            if (!line(in.substr(0, end))) return;
            until = Steady::now() + Idle;
        }
        if (in.size() > LongestLine) return;
        if (Steady::now() >= until) {
            if (!greeted_) return;
            until = Steady::now() + Idle;
            if (owed_.empty()) order({Kind::Ping, 0, list("ping\n")});
        }
    }
}

// One line from mpd; false: this is no mpd, or not the conversation it should be.
bool Mpd::line(const std::string& l) {
    if (!greeted_) {
        greeted_ = l.rfind("OK MPD", 0) == 0;
        if (greeted_) {
            link_ = Link::Up;
            const std::lock_guard lock(mutex_);
            orders_.push_front({Kind::Decoders, 0, list("decoders\n")});  // it may be another one than before
        }
        return greeted_;
    }
    if (owed_.empty()) return false;
    if (l == "OK" || l.rfind("ACK", 0) == 0) {
        finished(l != "OK", l);
        return true;
    }
    const auto colon = l.find(": ");
    if (colon == l.npos) return true;
    const auto key = l.substr(0, colon), value = l.substr(colon + 2);
    if (key == "state") reading_.playing = value == "play";
    else if (key == "bitrate") reading_.decoding = reading_.decoding || (value != "0" && !value.empty());
    else if (key == "audio") reading_.decoding = reading_.decoding || !value.empty();
    else if (key == "error") reading_.failed = true;
    else if (key == "suffix") endings_.insert(value);
    else if (key == "elapsed") {
        double seconds;
        if (std::from_chars(value.data(), value.data() + value.size(), seconds).ec == std::errc()) reading_.elapsed = seconds;
    }
    return true;
}

// The end of the oldest answer owed.
void Mpd::finished(bool refused, const std::string& l) {
    const Order o = std::move(owed_.front());
    owed_.pop_front();
    auto r = std::exchange(reading_, {});
    r.start = o.start;
    auto endings = std::exchange(endings_, {});
    if (o.kind == Kind::Decoders) {
        const std::lock_guard lock(mutex_);
        plays_ = std::move(endings);
    }
    if (o.kind == Kind::Play) {
        begun_ = o.start;
        if (!refused) return;
        // "ACK [4@…]": this client may not. Anything else is about the station.
        r.failed = true;
        if (l.rfind("ACK [4@", 0) == 0) r.what = Reading::Refused;
        heard_(r);
    } else if (o.kind == Kind::Status) {
        if (refused) r.what = Reading::Refused;
        r.fresh = begun_ != o.start;
        heard_(r);
    }
}

}  // namespace ivx::radio
