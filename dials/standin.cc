// A stand-in for the car's two dials (README.md): six keys of the keyboards that are plugged in, whichever window has them.
// It is given every key that is typed, so nothing here says or keeps one.
#include "lib/DialSource.hh"

#include <linux/input.h>
#include <linux/uinput.h>
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <utility>

namespace system_dials {
namespace {

namespace rt = ::theia::runtime;

constexpr rt::TipcAddr SystemUi{0xD0495306u, 0u, "dial_port"};

// Beside the dials' moves: two fingers on the left pane, one size smaller or larger.
constexpr int Smaller = -1, Larger = -2;

// What a key of one keyboard means; 0: nothing. A key held down goes on turning, and presses once.
class Keys {
public:
    int move(const input_event& e) {
        if (e.type == EV_SYN && e.code == SYN_DROPPED) held_ = 0;  // what was let go meanwhile is not known
        if (e.type != EV_KEY) return 0;
        constexpr int modifiers[] = {KEY_LEFTCTRL, KEY_RIGHTCTRL, KEY_LEFTSHIFT, KEY_RIGHTSHIFT, KEY_LEFTALT, KEY_RIGHTALT, KEY_LEFTMETA, KEY_RIGHTMETA};
        for (unsigned i = 0; i < std::size(modifiers); ++i)
            if (e.code == modifiers[i]) held_ = e.value ? held_ | 1u << i : held_ & ~(1u << i);
        if (!e.value || held_) return 0;
        const bool again = e.value == 2;
        switch (e.code) {
        case KEY_F1: return DIAL_LEFT_BACK;
        case KEY_F2: return again ? 0 : DIAL_LEFT_PRESSED;
        case KEY_F3: return DIAL_LEFT_FORWARD;
        case KEY_F5: return DIAL_RIGHT_BACK;
        case KEY_F6: return again ? 0 : DIAL_RIGHT_PRESSED;
        case KEY_F7: return DIAL_RIGHT_FORWARD;
        case KEY_F8: return again ? 0 : Smaller;
        case KEY_F9: return again ? 0 : Larger;
        default: return 0;
        }
    }

private:
    unsigned held_ = 0;
};

// Two fingers for a person who has a mouse: a touch screen that is not there (/dev/uinput). They come down on the left pane, go
// sideways and are lifted, by the road that any finger takes. The places are the emulator's screen's, 1280 by 400.
class Fingers {
public:
    Fingers() : fd_(::open("/dev/uinput", O_WRONLY | O_CLOEXEC)) {
        if (fd_ < 0) return;
        uinput_setup screen{};
        screen.id = {BUS_VIRTUAL, 0, 0, 1};
        std::snprintf(screen.name, sizeof screen.name, "IVX stand-in: two fingers");
        bool made = !::ioctl(fd_, UI_SET_EVBIT, EV_KEY) && !::ioctl(fd_, UI_SET_KEYBIT, BTN_TOUCH) && !::ioctl(fd_, UI_SET_EVBIT, EV_ABS) &&
                    !::ioctl(fd_, UI_SET_PROPBIT, INPUT_PROP_DIRECT);
        const std::pair<int, int> axes[] = {{ABS_X, 1279}, {ABS_Y, 399}, {ABS_MT_SLOT, 1}, {ABS_MT_TRACKING_ID, 65535}, {ABS_MT_POSITION_X, 1279}, {ABS_MT_POSITION_Y, 399}};
        for (const auto& [code, most] : axes) {
            uinput_abs_setup axis{};
            axis.code = uint16_t(code);
            axis.absinfo.maximum = most;
            if (code != ABS_MT_SLOT && code != ABS_MT_TRACKING_ID) axis.absinfo.resolution = 4;
            made = made && !::ioctl(fd_, UI_ABS_SETUP, &axis);
        }
        if (!made || ::ioctl(fd_, UI_DEV_SETUP, &screen) || ::ioctl(fd_, UI_DEV_CREATE)) ::close(std::exchange(fd_, -1));
    }
    ~Fingers() { if (fd_ >= 0) ::close(fd_); }
    Fingers(const Fingers&) = delete;
    Fingers& operator=(const Fingers&) = delete;

    bool there() const { return fd_ >= 0; }

    // One size larger, to the right, or smaller.
    void swipe(int by) {
        constexpr int Steps = 12, Way = 140;
        const int from = by > 0 ? 120 : 260;
        for (int i = 0; i <= Steps; ++i) {
            const int x = from + by * Way * i / Steps;
            for (int finger = 0; finger < 2; ++finger) {
                say(EV_ABS, ABS_MT_SLOT, finger);
                if (!i) say(EV_ABS, ABS_MT_TRACKING_ID, next_++ & 0xffff);
                say(EV_ABS, ABS_MT_POSITION_X, x);
                say(EV_ABS, ABS_MT_POSITION_Y, finger ? 270 : 130);
            }
            if (!i) say(EV_KEY, BTN_TOUCH, 1);
            say(EV_ABS, ABS_X, x);
            say(EV_ABS, ABS_Y, 130);
            say(EV_SYN, SYN_REPORT, 0);
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
        for (int finger = 0; finger < 2; ++finger) {
            say(EV_ABS, ABS_MT_SLOT, finger);
            say(EV_ABS, ABS_MT_TRACKING_ID, -1);
        }
        say(EV_KEY, BTN_TOUCH, 0);
        say(EV_SYN, SYN_REPORT, 0);
    }

private:
    void say(int type, int code, int value) {
        input_event e{};
        e.type = uint16_t(type);
        e.code = uint16_t(code);
        e.value = value;
        [[maybe_unused]] const auto n = ::write(fd_, &e, sizeof e);
    }

    int fd_;
    int next_ = 1;
};

class Keyboards {
public:
    explicit Keyboards(DialSource& node) : node_(node), thread_([this] { run(); }) {}
    ~Keyboards() {
        eventfd_write(stop_, 1);
        thread_.join();
        for (const auto& [_, one] : open_) ::close(one.fd);
        ::close(stop_);
    }

private:
    struct One {
        int fd;
        Keys keys;
    };

    static bool keyboard(int fd) {
        struct stat s;
        if (!::fstat(fd, &s) && S_ISFIFO(s.st_mode)) return true;  // a test's
        unsigned char bits[KEY_MAX / 8 + 1] = {};
        const auto has = [&](int key) { return bits[key / 8] >> key % 8 & 1; };
        return ::ioctl(fd, EVIOCGBIT(EV_KEY, sizeof bits), bits) >= 0 && has(KEY_F1) && has(KEY_F7);
    }

    void look() {
        const char* from = std::getenv("IVX_DIALS_STANDIN_FROM");
        std::error_code none;
        bool refused = false;
        const auto before = open_.size();
        for (const auto& file : std::filesystem::directory_iterator(from ? from : "/dev/input", none)) {
            const auto path = file.path().string();
            if (file.path().filename().string().rfind("event", 0) || open_.count(path)) continue;
            const int fd = ::open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
            if (fd < 0) refused |= errno == EACCES || errno == EPERM;
            else if (keyboard(fd)) open_[path] = {fd, {}};
            else ::close(fd);
        }
        if (open_.size() != before) node_.log().warn(("STAND-IN: the dials are F1 F2 F3 and F5 F6 F7 of keyboards: " + std::to_string(open_.size())).c_str());
        if (refused && !refused_) node_.log().error("there are input devices that may not be read here");
        refused_ = refused;
    }

    // False: it is gone.
    bool read(One& one) {
        input_event e[32];
        ssize_t n;
        while ((n = ::read(one.fd, e, sizeof e)) > 0)
            for (size_t i = 0; i < size_t(n) / sizeof *e; ++i)
                if (const int move = one.keys.move(e[i])) tell(move);
        return n < 0 && (errno == EAGAIN || errno == EINTR);
    }

    void tell(int move) {
        if (move < 0) {
            if (fingers_.there()) fingers_.swipe(move == Larger ? 1 : -1);
            return;
        }
        DialMoved m{};
        m.move = static_cast<DialMove>(move);
        const bool there = rt::cast(node_, m, SystemUi, nullptr, 100);
        if (there != there_) node_.log().info(there ? "the System UI takes them" : "no System UI: a turn is for nothing");
        there_ = there;
    }

    void run() {
        node_.log().info(fingers_.there() ? "two fingers on the left pane: F8 smaller, F9 larger" : "no /dev/uinput: F8 and F9 are for nothing");
        for (;;) {
            look();
            for (const auto next = std::chrono::steady_clock::now() + std::chrono::seconds(2); std::chrono::steady_clock::now() < next;) {
                std::vector<pollfd> all{{stop_, POLLIN, 0}};
                for (const auto& [_, one] : open_) all.push_back({one.fd, POLLIN, 0});
                const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(next - std::chrono::steady_clock::now()).count();
                if (::poll(all.data(), all.size(), int(std::max<long>(left, 0)) + 1) <= 0) continue;
                if (all[0].revents) return;
                size_t i = 1;
                for (auto at = open_.begin(); at != open_.end();) {
                    if (all[i++].revents && !read(at->second)) {
                        ::close(at->second.fd);
                        at = open_.erase(at);
                    } else {
                        ++at;
                    }
                }
            }
        }
    }

    DialSource& node_;
    Fingers fingers_;
    const int stop_ = ::eventfd(0, EFD_CLOEXEC);
    std::map<std::string, One> open_;
    bool refused_ = false, there_ = false;
    std::thread thread_;  // the last: it uses the others
};
std::unique_ptr<Keyboards> keyboards;

}  // namespace

void DialSource::init(DialSourceState&) { keyboards = std::make_unique<Keyboards>(*this); }
void DialSource::handle_info(const char*, DialSourceState&) {}

}  // namespace system_dials
