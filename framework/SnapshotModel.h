#pragma once

#include <QChronoTimer>
#include <QObject>
#include <algorithm>
#include <cstdint>

namespace ivx {

// One read-only scalar projection per scoped subscription, on the GUI thread.
// Times use the same monotonic nanosecond clock as the adapter.
class SnapshotModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed FINAL)
    Q_PROPERTY(quint32 value READ value NOTIFY changed FINAL)

public:
    SnapshotModel() {
        expiry_.setSingleShot(true);
        expiry_.setTimerType(Qt::PreciseTimer);
        connect(&expiry_, &QChronoTimer::timeout, this, [this] { invalidate(deadline_); });
    }

    bool available() const { return available_; }
    quint32 value() const { return available_ ? value_ : 0; }

    void invalidate(uint64_t now) {
        expiry_.stop();
        floor_ = std::max(floor_, now);
        if (available_) {
            available_ = false;
            emit changed();
        }
    }

    void revoke() {
        revoked_ = true;
        invalidate(0);
    }

signals:
    void changed();

protected:
    bool publish(quint32 value, uint64_t revision, uint64_t sequence,
                 uint64_t observed, uint64_t deadline, uint64_t now) {
        if (revoked_ || !revision || !sequence || observed < floor_ || observed > now ||
            now >= deadline || deadline - now > INT64_MAX || sequence < sequence_ ||
            revision < revision_ || (revision == revision_ && value != value_))
            return false;
        revision_ = revision;
        sequence_ = sequence;
        floor_ = observed;
        deadline_ = deadline;
        value_ = value;
        available_ = true;
        expiry_.setInterval(std::chrono::nanoseconds(deadline - now));
        expiry_.start();
        emit changed();
        return true;
    }

private:
    QChronoTimer expiry_;
    uint64_t revision_ = 0, sequence_ = 0, floor_ = 0, deadline_ = 0;
    quint32 value_ = 0;
    bool available_ = false, revoked_ = false;
};

}  // namespace ivx
