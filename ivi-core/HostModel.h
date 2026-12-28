#pragma once

#include <QObject>
#include "Scheme.h"
#include <QScopeGuard>
#include <functional>
#include <utility>

namespace ivx {

// What the host gives a feature's QML as `model`, on the Qt thread: a snapshot
// projection (SnapshotModel, the FM fixture) or what a plugin's view node holds (NodeModel).
// Core owns it and revokes it before the feature's code is unloaded.
class HostModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed FINAL)
    Q_PROPERTY(bool typing READ typing NOTIFY changed FINAL)  // text may be typed now: the car is known to be parked
    Q_PROPERTY(bool folded READ folded NOTIFY changed FINAL)  // it has the left pane, and the pane is folded away: not seen, not left
    // How much of the screen its expanded view has: third, two_thirds or whole. The shell's word, and never made of a width.
    Q_PROPERTY(QString room READ room NOTIFY changed FINAL)
    // Which node of its menu (view.menu) its full page shows: the path, as "seats/driver", or empty for its own page. The shell's word, as the room.
    Q_PROPERTY(QString view READ view NOTIFY changed FINAL)
    // Day or night (ivx-docs IVX-HMI-DAY): the palette the System UI shows, "day" or "night". The shell's word, as the room.
    Q_PROPERTY(QString mode READ mode NOTIFY changed FINAL)
    // The colour scheme of that mode (ivx-docs IVX-HMI-VIEW §5): the roles of ivx.js's CSS variables, `model.scheme.bg` and so on.
    // A view with a look of its own draws with these and writes no colour of its own.
    Q_PROPERTY(QVariantMap scheme READ scheme NOTIFY changed FINAL)

public:
    virtual bool available() const = 0;
    virtual void revoke() = 0;
    bool typing() const { return typing_; }
    void allowTyping(bool yes) {
        if (std::exchange(typing_, yes) != yes) emit changed();
    }

    bool folded() const { return folded_; }
    void fold(bool yes) {
        if (std::exchange(folded_, yes) != yes) emit changed();
    }
    QString room() const { return room_; }
    void give(const QString& room) {
        if (std::exchange(room_, room) != room) emit changed();
    }
    QString view() const { return view_; }
    void showView(const QString& view) {
        if (std::exchange(view_, view) != view) emit changed();
    }
    // A page asks for one of its own menu's nodes (view.menu) to be shown, as when what it shows moves to another of them (its
    // doors open by Nina's word while it shows the seats). The shell decides, only while its full page is up and only for a node
    // of its own tree; then `view` and the top bar's menu say it together (IVX-HMI-BAR). A page never switches its nodes alone.
    Q_INVOKABLE void askView(const QString& view) { emit viewAsked(view); }
    QString mode() const { return mode_; }
    QVariantMap scheme() const { return ivx::scheme(mode_); }
    void setMode(const QString& mode) {
        if (std::exchange(mode_, mode) != mode) emit changed();
    }

signals:
    void changed();
    void viewAsked(const QString& view);

protected:
    // A queued callback alone can run inside a nested Qt event loop. Post
    // teardown only after the outermost protected call has returned.
    auto dispatch() {
        ++dispatchDepth_;
        return qScopeGuard([this] {
            if (--dispatchDepth_ == 0 && onIdle_) std::exchange(onIdle_, {})();
        });
    }

    virtual void halt() = 0;  // Stop timers and input. No signals.

    bool revoked_ = false;
    bool typing_ = false, folded_ = false;
    QString room_ = "two_thirds";
    QString view_;
    QString mode_ = "night";

private:
    void retire(std::function<void()> schedule) {
        revoked_ = true;
        halt();  // Registry already notified Stopping. No teardown signals.
        if (dispatchDepth_) onIdle_ = std::move(schedule);
        else schedule();
    }

    friend class Registry;
    int dispatchDepth_ = 0;
    std::function<void()> onIdle_;
};

}  // namespace ivx
