#include "dials/usb/Reader.hh"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <poll.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>

namespace ivx::dial {
namespace {

constexpr int64_t LookEach = 500;  // ms: how soon a dial that was plugged in is found
constexpr int64_t TooSoon = 500;   // ms: a press sooner after the question than anybody can have read it is no answer

int64_t boottime() {
    timespec t{};
    ::clock_gettime(CLOCK_BOOTTIME, &t);
    return int64_t(t.tv_sec) * 1000 + t.tv_nsec / 1000000;
}

}  // namespace

Reader::Reader(std::string from, std::string kept, Told told, Say say, Clock clock)
    : from_(std::move(from)), kept_(std::move(kept)), told_(std::move(told)), say_(std::move(say)), clock_(clock ? std::move(clock) : boottime) {
    faces_[0].side = Side::Left;
    faces_[1].side = Side::Right;
    load();
}

Reader::~Reader() {
    for (const auto& [_, port] : ports_) ::close(port.fd);
}

// "left NAME" and "right NAME", two different ones. Anything else is as no file.
void Reader::load() {
    std::ifstream file(kept_);
    if (!file) return;
    std::string a, b, more;
    const bool two = std::getline(file, a) && std::getline(file, b) && !std::getline(file, more);
    if (two && !a.compare(0, 5, "left ") && !b.compare(0, 6, "right ")) {
        a.erase(0, 5), b.erase(0, 6);
        if (isName(a) && isName(b) && a != b) left_ = a, right_ = b;
    }
    if (left_.empty()) say_(true, "the file that says which dial is left cannot be read as one: it is asked again");
}

// Whole or not at all, also when the power goes.
bool Reader::keep() {
    const std::string text = "left " + left_ + "\nright " + right_ + "\n", part = kept_ + ".new";
    const int fd = ::open(part.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) return false;
    const bool written = ::write(fd, text.data(), text.size()) == ssize_t(text.size()) && !::fsync(fd);
    return !::close(fd) && written && !::rename(part.c_str(), kept_.c_str());
}

void Reader::look() {
    std::error_code none;
    bool refused = false;
    for (const auto& file : std::filesystem::directory_iterator(from_, none)) {
        const auto path = file.path().string();
        if (ports_.count(path)) continue;
        struct stat s;
        if (::stat(path.c_str(), &s) || !S_ISCHR(s.st_mode)) continue;
        if (std::any_of(ports_.begin(), ports_.end(), [&](const auto& p) { return p.second.device == s.st_rdev; })) continue;
        const int fd = ::open(path.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
        termios t;
        if (fd < 0) {
            refused |= errno == EACCES || errno == EPERM;
            continue;
        }
        if (::tcgetattr(fd, &t)) {
            ::close(fd);
            continue;
        }
        ::cfmakeraw(&t);
        t.c_cflag |= CLOCAL | CREAD;
        ::cfsetspeed(&t, B115200);  // USB has none; but 1200 would send the board to its loader
        ::tcsetattr(fd, TCSANOW, &t);
        ::tcflush(fd, TCIOFLUSH);  // what was said to nobody
        auto& port = ports_[path];
        port.fd = fd;
        port.device = s.st_rdev;
        port.due = clock_();
        port.out = "\n";  // ends what another may have begun to tell it
    }
    if (refused && !refused_) say_(true, "there is a dial's port that may not be opened here: is the udev rule installed, and this user in its group?");
    refused_ = refused;
}

bool Reader::there(const Port& port) const { return !port.name.empty() && clock_() - port.heard <= Silent; }

bool Reader::there(Side side) const {
    return std::any_of(ports_.begin(), ports_.end(), [&](const auto& p) { return side != Side::None && p.second.side == side && there(p.second); });
}

bool Reader::flush(Port& port) {
    while (!port.out.empty()) {
        const ssize_t n = ::write(port.fd, port.out.data(), port.out.size());
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return n == 0 || errno == EAGAIN;
        port.out.erase(0, size_t(n));
    }
    return true;
}

bool Reader::read(Port& port) {
    char bytes[1024];
    const ssize_t n = ::read(port.fd, bytes, sizeof bytes);
    if (n <= 0) return n < 0 && (errno == EAGAIN || errno == EINTR);
    for (ssize_t i = 0; i < n; ++i)
        port.lines.take(bytes[i], [&](std::string_view line) {
            if (const auto m = fromDial(line)) heard(port, *m);
        });
    return true;
}

void Reader::heard(Port& port, const FromDial& m) {
    const auto now = clock_();
    if (m.what == FromDial::Hello) {
        if (m.protocol != Protocol) {
            if (!port.other) say_(true, "dial " + m.name + ", " + m.version + ", speaks protocol " + std::to_string(m.protocol) + ", not " + std::to_string(Protocol) + ": it is not used");
            port.other = true;
            port.name.clear();
            return;
        }
        // It may have started anew: its clock too, and it shows nothing.
        if (port.name != m.name) say_(false, "dial " + m.name + ", " + m.version + ", is plugged in");
        port.other = false;
        port.name = m.name, port.version = m.version;
        port.heard = now, port.due = now;
        port.moment.reset(), port.shown.reset();
        port.beaten = 0;
        settle();
        return;
    }
    if (port.name.empty()) return;
    const bool back = !there(port);
    port.heard = now;
    if (back) settle();
    if (m.what == FromDial::Move) return moved(port, m);
    if (m.n != port.beat || !port.beaten) return;
    // The moment that says most is kept: the shortest way there and back, and two crystals drift apart by 0.2 ms in a second at most.
    const Moment moment{port.beaten, m.ms, now - port.beaten};
    port.beaten = 0;
    if (!port.moment || moment.trip <= port.moment->trip + (now - port.moment->sent) / 5000) port.moment = moment;
}

void Reader::moved(Port& port, const FromDial& m) {
    if (!port.moment) return;
    const auto now = clock_();
    // Its age at most: the dial's clock is taken to have stood at `ms` as early as it can have.
    const int64_t age = now - port.moment->sent - int32_t(m.ms - port.moment->ms);
    if (age > Late) ++late_;
    if (age > Late || age < -50) return;
    if (port.side != Side::None) return told_(port.side, m.kind, now - std::max<int64_t>(age, 0));
    if (port.asks != Asks::PressLeft || m.kind != Kind::Pressed || now - age < askedAt_ + TooSoon) return;
    left_ = port.name;
    right_ = asked_.first == left_ ? asked_.second : asked_.first;
    if (!keep()) say_(true, "which dial is left cannot be kept: it is asked again at the next start");
    settle();
}

// Who is who now. A name that two say says nothing.
void Reader::settle() {
    std::vector<Port*> speaking, one;
    for (auto& [_, port] : ports_) {
        port.side = Side::None;
        port.asks = Asks::Nothing;
        if (there(port)) speaking.push_back(&port);
    }
    auto asks = Asks::Nothing;
    for (auto* port : speaking) {
        if (std::count_if(speaking.begin(), speaking.end(), [&](const auto* p) { return p->name == port->name; }) == 1) one.push_back(port);
        else port->asks = asks = Asks::OneName;
    }
    const auto known = [&](const Port* p) { return p->name == left_ || p->name == right_; };
    const auto count = std::count_if(one.begin(), one.end(), known);
    if (one.size() == 2 && count < 2 && asks == Asks::Nothing) {
        asks = one[0]->asks = one[1]->asks = Asks::PressLeft;
        auto two = std::minmax(one[0]->name, one[1]->name);
        if (std::pair<std::string, std::string> pair(two); pair != asked_) asked_ = pair, askedAt_ = clock_();
    } else {
        asked_ = {};
        for (auto* port : one) {
            if (known(port)) port->side = port->name == left_ ? Side::Left : Side::Right;
            else if (count < 2 && one.size() < 3) port->asks = Asks::OtherDial;
        }
        if (asks == Asks::Nothing && count < 2 && count < std::ptrdiff_t(one.size())) asks = Asks::OtherDial;
    }
    if (asks == asks_) return;
    asks_ = asks;
    switch (asks) {
    case Asks::Nothing: if (!left_.empty()) say_(false, "left is " + left_ + ", right is " + right_); break;
    case Asks::OtherDial: say_(false, "a dial is neither the left nor the right one: there must be two to ask which is which"); break;
    case Asks::PressLeft: say_(false, "which of two dials is the left one: a person is to press it"); break;
    case Asks::OneName: say_(true, "two dials say the same name: neither is used"); break;
    }
}

// What is due to it. Nothing is added for a port that has not taken the last: what waits there is never more than one of each line.
void Reader::speak(Port& port) {
    const auto now = clock_();
    if (!port.out.empty() && port.out != "\n") return;
    if (now >= port.due) {
        if (there(port)) port.out += beatLine(++port.beat), port.beaten = now;
        else port.out += "hello\n";
        port.due = now + Beat;
    }
    if (!there(port)) return;
    Face face;
    if (port.side != Side::None) {
        face = faces_[port.side == Side::Right];
        face.asleep = asleep_;
    } else {
        face.title = port.asks == Asks::PressLeft ? "Press the left dial"
                     : port.asks == Asks::OtherDial ? "Connect the other dial"
                     : port.asks == Asks::OneName   ? "Two with one name"
                                                    : "One dial too many";
    }
    face.day = day_;
    const auto& old = port.shown;
    if (!old || old->side != face.side) port.out += sideLine(face.side);
    if (!old || old->title != face.title) port.out += titleLine(face.title);
    if (!old || old->words != face.words) port.out += wordsLine(face.words);
    if (!old || !(old->value == face.value)) port.out += valueLine(face.value);
    if (!old || old->turns != face.turns) port.out += turnsLine(face.turns);
    if (!old || old->day != face.day) port.out += lookLine(face.day);
    if (!old || old->asleep != face.asleep) port.out += asleepLine(face.asleep);
    port.shown = face;
}

void Reader::show(Side side, std::string title, std::optional<Value> value, std::string words, bool turns) {
    if (side == Side::None) return;
    auto& face = faces_[side == Side::Right];
    face.title = asTitle(title);
    face.value = value && isValue(*value) ? value : std::nullopt;
    face.words = asTitle(words);
    face.turns = turns;
}

void Reader::light(bool day, bool asleep) { day_ = day, asleep_ = asleep; }

bool Reader::step(int ms, int stop) {
    const auto now = clock_();
    if (!everLooked_ || now - looked_ >= LookEach) look(), looked_ = now, everLooked_ = true;
    settle();  // one may have fallen silent
    int64_t wait = std::min<int64_t>(ms, looked_ + LookEach - now);
    std::vector<pollfd> all{{stop, POLLIN, 0}};
    std::vector<std::string> paths;
    for (auto at = ports_.begin(); at != ports_.end();) {
        auto& port = at->second;
        speak(port);
        if (!flush(port)) {
            if (!port.name.empty()) say_(false, "dial " + port.name + " is unplugged");
            ::close(port.fd);
            at = ports_.erase(at);
            continue;
        }
        if (port.out.empty()) wait = std::min(wait, port.due - now);  // else the port wakes us, when it takes more
        all.push_back({port.fd, short(port.out.empty() ? POLLIN : POLLIN | POLLOUT), 0});
        paths.push_back(at->first);
        ++at;
    }
    if (::poll(all.data(), all.size(), int(std::max<int64_t>(wait, 0))) <= 0) return true;
    if (all[0].revents) return false;
    bool gone = false;
    for (size_t i = 0; i < paths.size(); ++i) {
        if (!(all[i + 1].revents & ~POLLOUT)) continue;
        const auto at = ports_.find(paths[i]);
        if (read(at->second)) continue;
        if (!at->second.name.empty()) say_(false, "dial " + at->second.name + " is unplugged");
        ::close(at->second.fd);
        ports_.erase(at);
        gone = true;
    }
    if (gone) settle();
    if (const auto late = std::exchange(late_, 0)) say_(true, std::to_string(late) + " moves of a dial came too late and are for nothing");
    return true;
}

}  // namespace ivx::dial
