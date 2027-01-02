#include "Dials.h"
#include <QElapsedTimer>
#include <ctime>

namespace ivx::ui {

void Dials::restBetween(qint64 ms, std::function<qint64()> clock) {
    const bool fresh = !clock_;
    clock_ = clock ? std::move(clock) : [since = [] { QElapsedTimer t; t.start(); return t; }()] { return since.elapsed(); };
    rest_ = ms;
    last_ = clock_() - ms;
    if (!fresh) return;
    QObject::connect(&host_, &PresentationHost::decided, &host_, [this](const exp::Decision& d) {
        if (!own_ && d.status == exp::DecisionStatus::Pending && d.kind != exp::IntentKind::Persona) moved_ = true;  // a new session asks for Home
    });
    QObject::connect(&host_, &PresentationHost::changed, &host_, [this] {
        const bool none = host_.projection().dials == exp::Dials::None;
        moved_ |= none != none_;
        none_ = none;
    });
    none_ = host_.projection().dials == exp::Dials::None;
}

void Dials::told(Dial event, qint64 made) {
    timespec now{};
    ::clock_gettime(CLOCK_BOOTTIME, &now);
    const qint64 age = qint64(now.tv_sec) * 1000 + now.tv_nsec / 1000000 - made;
    const bool was = std::exchange(late_, age < 0 || age > Late);
    if (!late_) return turn(event);
    if (!was) qWarning("a move of a dial came %lld ms late, and is for nothing, as are others until one comes in time", static_cast<long long>(age));
}

bool Dials::held(Dial event) {
    if (!rest_ || event == Dial::LeftBack || event == Dial::LeftForward) return false;
    const auto now = clock_();
    const bool turning = now - last_ < rest_;
    if (!turning) moved_ = false;
    last_ = now;
    return moved_;
}

void Dials::turn(Dial event) {
    if (held(event)) return;
    own_ = true;
    const std::shared_ptr<void> done(nullptr, [this](void*) { own_ = false; });
    host_.use();
    if (event != Dial::LeftBack && event != Dial::LeftForward) host_.touched();  // those two are the volume's
    if (host_.projection().dials != exp::Dials::None && host_.toPage(event)) return;
    if (event == Dial::LeftBack || event == Dial::LeftForward) {
        audio_.stepVolume(event == Dial::LeftForward ? 1 : -1);
        return;
    }
    switch (host_.projection().dials) {
    case exp::Dials::None:
        return;
    case exp::Dials::Settings:
        if (event == Dial::LeftPressed) host_.expandMarked();
        else if (event != Dial::RightPressed) host_.mark(event == Dial::RightForward ? 1 : -1);
        else if (!host_.leaveMarked()) host_.close({}, "encoder");
        return;
    case exp::Dials::Home:
        if (event == Dial::LeftPressed) host_.expandMarked();
        else if (event == Dial::RightPressed) host_.unmark();
        else host_.mark(event == Dial::RightForward ? 1 : -1);
        return;
    case exp::Dials::Card:
        if (event == Dial::LeftPressed) host_.dock();
        else if (event == Dial::RightPressed) host_.close({}, "encoder");
        else if (event == Dial::RightForward) host_.next();
        else host_.previous();
        return;
    }
}

}  // namespace ivx::ui
