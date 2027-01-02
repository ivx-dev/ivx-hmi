#include "port/DialPort.h"
#include "IvxLog.h"

#include "lib/DialPort.hh"
#include "lib/DialSource.hh"

#include "TipcMux.hh"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <mutex>
#include <optional>

namespace rt = ::theia::runtime;

namespace system_dials {
void DialPort::init(DialPortState&) {}
void DialPort::handle_info(const char* what, DialPortState& s) {
    if (!std::strcmp(what, "due")) s.due();
}
void DialPort::handle_cast(const DialMoved& m, DialPortState& s) { s.moved(m); }
void DialPort::handle_cast(const DialsThere& m, DialPortState& s) { s.there(m); }
}  // namespace system_dials

namespace ivx {
namespace {

using Clock = std::chrono::steady_clock;

// Cut at a whole character.
template <size_t N> void put(char (&to)[N], const QString& text) {
    const auto bytes = text.toUtf8();
    qsizetype n = std::min<qsizetype>(bytes.size(), N - 1);
    while (n < bytes.size() && n > 0 && (uchar(bytes[n]) & 0xC0) == 0x80) --n;
    std::memcpy(to, bytes.constData(), size_t(n));
    to[n] = 0;
}

system_dials_DialFace wire(const DialFace& now) {
    system_dials_DialFace m{};
    put(m.title, now.title);
    put(m.value, now.value);
    put(m.unit, now.unit);
    m.turns = now.turns, m.ranged = now.ranged;
    m.at = now.at, m.least = now.least, m.most = now.most;
    return m;
}

std::optional<Dial> move(system_dials_DialMove m) {
    using namespace system_dials;
    switch (m) {
    case DIAL_LEFT_BACK: return Dial::LeftBack;
    case DIAL_LEFT_PRESSED: return Dial::LeftPressed;
    case DIAL_LEFT_FORWARD: return Dial::LeftForward;
    case DIAL_RIGHT_BACK: return Dial::RightBack;
    case DIAL_RIGHT_PRESSED: return Dial::RightPressed;
    case DIAL_RIGHT_FORWARD: return Dial::RightForward;
    default: return {};
    }
}

DialsThere::Ask ask(system_dials_DialsAsk a) {
    using namespace system_dials;
    switch (a) {
    case DIALS_ASK_OTHER_DIAL: return DialsThere::Ask::OtherDial;
    case DIALS_ASK_PRESS_LEFT: return DialsThere::Ask::PressLeft;
    case DIALS_ASK_ONE_NAME: return DialsThere::Ask::OneName;
    default: return DialsThere::Ask::Nothing;
    }
}

class Link final : public DialLink {
public:
    Link() {
        node_.state().moved = [this](const system_dials_DialMoved& m) {
            if (const auto what = move(m.move)) moved(*what, qint64(m.made_ms));
        };
        node_.state().there = [this](const system_dials_DialsThere& m) {
            there({m.left, m.right, ask(m.asks)});
            {
                const std::lock_guard lock(mutex_);
                heard_ = Clock::now();
            }
            say();  // the answer: who reads them may have started just now
        };
        node_.state().due = [this] { say(); };
    }
    ~Link() override {
        mux_.stop();
        if (running_) node_.stop("end");
    }

    bool start() override {
        using system_dials::DialPort;
        // TIPC would share the moves out between two of us: so ask who is there first.
        if (rt::TipcClient other; other.connect(DialPort::kTipcType, DialPort::kTipcInstance, 50, 50)) {
            ivx::log::say(ivx::log::Warn, "another System UI has the dials' address: here they do nothing\n");
            return false;
        }
        auto* bound = mux_.bind_node(node_, DialPort::kTipcType, DialPort::kTipcInstance);
        if (!bound) {
            ivx::log::say(ivx::log::Warn, "TIPC gives the dials no address: they do nothing\n");
            return false;
        }
        mux_.register_cast<system_dials_DialMoved>(bound, node_);
        mux_.register_cast<system_dials_DialsThere>(bound, node_);
        mux_.start();
        node_.start();
        const std::lock_guard lock(mutex_);
        return running_ = true;
    }

    void show(const DialFaces& now) override {
        {
            const std::lock_guard lock(mutex_);
            if (faces_ == now) return;
            faces_ = now;
            if (!running_ || due_ || !heard_ || Clock::now() - *heard_ > std::chrono::seconds(3)) return;
            due_ = true;
        }
        rt::post_info(node_, "due");  // not on the caller's thread, the Qt thread: who should take it may not be there
    }

private:
    void say() {  // on the node's thread
        system_dials_DialsShown m{};
        {
            const std::lock_guard lock(mutex_);
            due_ = false;
            if (!faces_) return;
            m.has_left = m.has_right = true;
            m.left = wire(faces_->left), m.right = wire(faces_->right);
            m.day = faces_->day, m.asleep = faces_->asleep;
        }
        using system_dials::DialSource;
        rt::cast(node_, m, rt::TipcAddr{DialSource::kTipcType, DialSource::kTipcInstance, DialSource::kNodeName}, nullptr, 100);
    }

    std::mutex mutex_;
    std::optional<DialFaces> faces_;
    std::optional<Clock::time_point> heard_;  // who reads dials with screens
    bool due_ = false, running_ = false;
    system_dials::DialPort node_;
    rt::TipcMux mux_;
};

}  // namespace

std::unique_ptr<DialLink> makeDialLink() { return std::make_unique<Link>(); }

}  // namespace ivx
