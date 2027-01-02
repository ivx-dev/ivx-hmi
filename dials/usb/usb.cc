// The car's two dials (../README.md, README.md here): what the boards on USB say, told to the System UI by Theia, and what the
// System UI says of them, shown on their screens. In the emulator ../standin.cc has this place. It opens no port by itself: the
// unit says which folder (IVX_DIALS_USB_FROM).
#include "dials/usb/Reader.hh"
#include "lib/DialSource.hh"

#include <sys/eventfd.h>
#include <unistd.h>

#include <atomic>
#include <cstdlib>
#include <ctime>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>

namespace system_dials {
namespace {

namespace rt = ::theia::runtime;
using ivx::dial::Kind;
using ivx::dial::Reader;
using ivx::dial::Side;

constexpr rt::TipcAddr SystemUi{0xD0495306u, 0u, "dial_port"};

// The reader's clock, and the one DialMoved is told by.
int64_t boottime() {
    timespec t{};
    ::clock_gettime(CLOCK_BOOTTIME, &t);
    return int64_t(t.tv_sec) * 1000 + t.tv_nsec / 1000000;
}

bool same(const DialsThere& a, const DialsThere& b) { return a.left == b.left && a.right == b.right && a.asks == b.asks; }

class Usb {
public:
    explicit Usb(DialSource& node) : node_(node), thread_([this] { run(); }) {}
    ~Usb() {
        ending_ = true;
        eventfd_write(wake_, 1);
        thread_.join();
        ::close(wake_);
    }

    // On the node's thread; the reader's takes it.
    void shown(const DialsShown& now) {
        {
            const std::lock_guard held(mutex_);
            shown_ = now;
        }
        eventfd_write(wake_, 1);
    }

private:
    template <class Message>
    void say(const Message& m) {
        const bool there = rt::cast(node_, m, SystemUi, nullptr, 100);
        if (there != there_) node_.log().info(there ? "the System UI takes them" : "no System UI: a turn is for nothing");
        there_ = there;
    }

    void tell(Side side, Kind kind, int64_t made) {
        DialMoved m{};
        const int of = kind == Kind::Back ? DIAL_LEFT_BACK : kind == Kind::Pressed ? DIAL_LEFT_PRESSED : DIAL_LEFT_FORWARD;
        m.move = static_cast<DialMove>(of + (side == Side::Right ? DIAL_RIGHT_BACK - DIAL_LEFT_BACK : 0));
        m.made_ms = uint64_t(made);
        say(m);
    }

    // What the System UI last said, on the dials; and nothing of it when it has gone.
    void show(Reader& reader, int64_t now) {
        std::optional<DialsShown> fresh;
        {
            const std::lock_guard held(mutex_);
            fresh = std::exchange(shown_, std::nullopt);
        }
        if (!fresh) {
            if (!heard_ || now - *heard_ <= ivx::dial::Silent) return;
            heard_.reset();
            reader.show(Side::Left, "");
            reader.show(Side::Right, "");
            reader.light(false, false);
            return;
        }
        heard_ = now;
        for (const auto side : {Side::Left, Side::Right}) {
            const auto& face = side == Side::Left ? fresh->left : fresh->right;
            const std::string value = face.value, unit = face.unit;
            std::optional<ivx::dial::Value> range;
            if (face.ranged) range = ivx::dial::Value{face.at, face.least, face.most};
            reader.show(side, face.title, range, value.empty() || unit.empty() ? value : value + ' ' + unit, face.turns);
        }
        reader.light(fresh->day, fresh->asleep);
    }

    void present(const Reader& reader, int64_t now) {
        DialsThere m{};
        m.left = reader.there(Side::Left);
        m.right = reader.there(Side::Right);
        switch (reader.asks()) {
        case Reader::Asks::Nothing: m.asks = DIALS_ASK_NOTHING; break;
        case Reader::Asks::OtherDial: m.asks = DIALS_ASK_OTHER_DIAL; break;
        case Reader::Asks::PressLeft: m.asks = DIALS_ASK_PRESS_LEFT; break;
        case Reader::Asks::OneName: m.asks = DIALS_ASK_ONE_NAME; break;
        }
        if (told_ && same(*told_, m) && now - toldAt_ < ivx::dial::Beat) return;
        told_ = m, toldAt_ = now;
        say(m);
    }

    void run() {
        const char* from = std::getenv("IVX_DIALS_USB_FROM");
        const char* kept = std::getenv("IVX_DIALS_USB_KEPT");
        if (!from || !kept) return node_.log().error("IVX_DIALS_USB_FROM and IVX_DIALS_USB_KEPT do not both name their place: no dial here");
        Reader reader(
            from, kept, [this](Side side, Kind kind, int64_t made) { tell(side, kind, made); },
            [this](bool wrong, const std::string& what) { wrong ? node_.log().warn(what.c_str()) : node_.log().info(what.c_str()); }, boottime);
        for (;;) {
            if (!reader.step(1000, wake_)) {
                eventfd_t n;
                eventfd_read(wake_, &n);
            }
            if (ending_) return;
            const auto now = boottime();
            show(reader, now);
            present(reader, now);
        }
    }

    DialSource& node_;
    const int wake_ = ::eventfd(0, EFD_CLOEXEC);
    std::atomic<bool> ending_ = false;
    std::mutex mutex_;
    std::optional<DialsShown> shown_;  // not taken yet
    bool there_ = false;
    std::optional<int64_t> heard_;  // when the System UI last said what to show
    std::optional<DialsThere> told_;
    int64_t toldAt_ = 0;
    std::thread thread_;  // the last: it uses the others
};
std::unique_ptr<Usb> usb;

}  // namespace

void DialSource::init(DialSourceState& s) {
    usb = std::make_unique<Usb>(*this);
    s.shown = [](const DialsShown& now) { usb->shown(now); };
}
void DialSource::handle_info(const char*, DialSourceState&) {}
void DialSource::handle_cast(const DialsShown& now, DialSourceState& s) { s.shown(now); }

}  // namespace system_dials
