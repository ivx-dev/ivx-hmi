#pragma once

// The one place that recognises the swipe which moves a border of the screen (IVX-HMI 20.11b): two fingers, or Ctrl and a
// drag of the mouse where a bench has one. IVX's shell and Nina's view both use it. It says over which window the hand was and
// which way it went; what comes of it is IVI Core's to say. Header only, Qt Quick.
//
// Both fingers go the same way, mostly sideways, far enough; it is said when the last of them is lifted. One finger, or two that
// go apart or together (a map's zoom), belong to what is under them. What the fingers had touched is told that they are gone.

#include <QCoreApplication>
#include <QGuiApplication>
#include <QHash>
#include <QMouseEvent>
#include <QPointer>
#include <QQuickWindow>
#include <QTouchEvent>
#include <functional>
#include <optional>
#include <utility>

namespace ivx {

class Swipe : public QObject {
public:
    static constexpr double Far = 48;  // how far both fingers go, or the mouse

    // `at`: the window under a point, any number of the caller's; negative: none. `step`: over which, and 1 to the right or
    // -1 to the left.
    Swipe(QQuickWindow* window, std::function<int(QPointF)> at, std::function<void(int, int)> step, QObject* parent = nullptr)
        : QObject(parent), window_(window), at_(std::move(at)), step_(std::move(step)) {}

    // Whose a swipe is whose two fingers came down on different windows; without it, or negative: nobody's, and it is none.
    std::function<int(int, int)> between;

    // Every event of the window goes through it first. True: it is the swipe's, and nobody else gets it.
    bool takes(QEvent* event) {
        if (telling_) return false;
        switch (event->type()) {
        case QEvent::TouchBegin:
            fingers_.clear();
            found_.reset();
            [[fallthrough]];
        case QEvent::TouchUpdate:
        case QEvent::TouchEnd:
        case QEvent::TouchCancel:
            return touched(static_cast<QTouchEvent*>(event));
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick:
        case QEvent::MouseMove:
        case QEvent::MouseButtonRelease:
            return moused(static_cast<QMouseEvent*>(event));
        default:
            return false;
        }
    }
    // While it tells the window that the fingers are gone: they are still down.
    bool telling() const { return telling_; }

private:
    struct Finger {
        QPointF from, to;
    };
    struct Found {
        int window, way;
    };

    int over(int a, int b) const { return a == b ? a : a < 0 || b < 0 || !between ? -1 : between(a, b); }

    static int way(const Finger& f) {
        const auto went = f.to - f.from;
        return std::abs(went.x()) < Far || std::abs(went.x()) < 2 * std::abs(went.y()) ? 0 : went.x() > 0 ? 1 : -1;
    }

    // Where each came down is kept here: a machine that is behind gives few of the frames between, or only the last.
    bool touched(QTouchEvent* event) {
        const bool ends = event->type() == QEvent::TouchEnd;
        if (event->type() == QEvent::TouchCancel) {
            fingers_.clear();
            return std::exchange(found_, std::nullopt).has_value();
        }
        for (const auto& point : event->points()) {
            if (point.state() == QEventPoint::Pressed || !fingers_.contains(point.id())) fingers_[point.id()] = {point.pressPosition(), point.position()};
            else fingers_[point.id()].to = point.position();
        }
        if (!found_ && fingers_.size() == 2) {
            const auto a = fingers_.cbegin().value(), b = std::next(fingers_.cbegin()).value();
            if (const int to = way(a); to && to == way(b))
                if (const int window = over(at_(a.from), at_(b.from)); window >= 0) {
                    found_ = Found{window, to};
                    tell(event->pointingDevice());
                }
        }
        if (!found_) return false;
        if (ends) {
            fingers_.clear();
            done();
        }
        return true;
    }

    // Qt Quick holds a movement back until its next frame, and a cancel would overtake it: what was under the fingers would then
    // see them once more and stay pressed for good. So that frame is asked for at once, while they are still down.
    void tell(const QPointingDevice* device) {
        telling_ = true;
        if (window_->isExposed()) {
            QEvent frame(QEvent::UpdateRequest);
            QCoreApplication::sendEvent(window_, &frame);
        }
        QTouchEvent cancel(QEvent::TouchCancel, device);
        if (window_) QCoreApplication::sendEvent(window_, &cancel);
        telling_ = false;
    }

    bool moused(QMouseEvent* event) {
        if (event->source() != Qt::MouseEventNotSynthesized) return false;
        const auto type = event->type();
        if (type == QEvent::MouseButtonPress || type == QEvent::MouseButtonDblClick) {
            if (mouse_) return true;  // another button meanwhile
            if (event->button() != Qt::LeftButton || event->buttons() != Qt::LeftButton || event->modifiers() != Qt::ControlModifier || at_(event->position()) < 0) return false;
            mouse_ = Finger{event->position(), event->position()};
            return true;
        }
        if (!mouse_) return false;
        if (type == QEvent::MouseMove && !(event->buttons() & Qt::LeftButton)) {  // its release went elsewhere
            mouse_.reset();
            return false;
        }
        mouse_->to = event->position();
        if (type == QEvent::MouseButtonRelease && event->button() == Qt::LeftButton) {
            const auto drag = *std::exchange(mouse_, std::nullopt);
            if (const int to = way(drag)) {
                found_ = Found{at_(drag.from), to};
                done();
            }
        }
        return true;
    }

    void done() {
        const auto found = std::exchange(found_, std::nullopt);
        if (found) step_(found->window, found->way);
    }

    QPointer<QQuickWindow> window_;
    std::function<int(QPointF)> at_;
    std::function<void(int, int)> step_;
    QHash<int, Finger> fingers_;          // all that came down since the first did
    std::optional<Finger> mouse_;         // while Ctrl's drag is on
    std::optional<Found> found_;          // it is one, and is not over
    bool telling_ = false;
};

}  // namespace ivx
