// The car's two dials (../README.md, README.md here): what the boards on USB say, told to the System UI by Theia. In the
// emulator ../standin.cc has this place. It opens no port by itself: the unit says which folder (IVX_DIALS_USB_FROM).
#include "dials/usb/Reader.hh"
#include "lib/DialSource.hh"

#include <sys/eventfd.h>
#include <unistd.h>

#include <cstdlib>
#include <memory>
#include <string>
#include <thread>

namespace system_dials {
namespace {

namespace rt = ::theia::runtime;
using ivx::dial::Kind;
using ivx::dial::Side;

constexpr rt::TipcAddr SystemUi{0xD0495306u, 0u, "dial_port"};

class Usb {
public:
    explicit Usb(DialSource& node) : node_(node), thread_([this] { run(); }) {}
    ~Usb() {
        eventfd_write(stop_, 1);
        thread_.join();
        ::close(stop_);
    }

private:
    void tell(Side side, Kind kind) {
        DialMoved m{};
        const int of = kind == Kind::Back ? DIAL_LEFT_BACK : kind == Kind::Pressed ? DIAL_LEFT_PRESSED : DIAL_LEFT_FORWARD;
        m.move = static_cast<DialMove>(of + (side == Side::Right ? DIAL_RIGHT_BACK - DIAL_LEFT_BACK : 0));
        const bool there = rt::cast(node_, m, SystemUi, nullptr, 100);
        if (there != there_) node_.log().info(there ? "the System UI takes them" : "no System UI: a turn is for nothing");
        there_ = there;
    }

    void run() {
        const char* from = std::getenv("IVX_DIALS_USB_FROM");
        const char* kept = std::getenv("IVX_DIALS_USB_KEPT");
        if (!from || !kept) return node_.log().error("IVX_DIALS_USB_FROM and IVX_DIALS_USB_KEPT do not both name their place: no dial here");
        ivx::dial::Reader reader(
            from, kept, [this](Side side, Kind kind) { tell(side, kind); },
            [this](bool wrong, const std::string& what) { wrong ? node_.log().warn(what.c_str()) : node_.log().info(what.c_str()); });
        while (reader.step(1000, stop_)) {}
    }

    DialSource& node_;
    const int stop_ = ::eventfd(0, EFD_CLOEXEC);
    bool there_ = false;
    std::thread thread_;  // the last: it uses the others
};
std::unique_ptr<Usb> usb;

}  // namespace

void DialSource::init(DialSourceState&) { usb = std::make_unique<Usb>(*this); }
void DialSource::handle_info(const char*, DialSourceState&) {}

}  // namespace system_dials
