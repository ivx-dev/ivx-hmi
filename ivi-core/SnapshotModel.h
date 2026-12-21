#pragma once

#include <QChronoTimer>
#include <QObject>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <functional>
#include <utility>

namespace ivx {

// One scoped projection on the Qt thread. For a simulated clock the driver
// calls expire() as it advances time. Live timers use steady_clock throughout.
class SnapshotModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed FINAL)
    Q_PROPERTY(quint32 value READ value NOTIFY changed FINAL)

public:
    using Clock = std::function<uint64_t()>;

    explicit SnapshotModel(Clock simulated = {}) : simulated_(std::move(simulated)) {
        expiry_.setSingleShot(true);
        expiry_.setTimerType(Qt::PreciseTimer);
        connect(&expiry_, &QChronoTimer::timeout, this, &SnapshotModel::expire);
    }

    virtual QByteArray binding() const = 0;
    virtual bool receive(const QByteArray& frame) = 0;

    static uint64_t steadyNow() {
        using namespace std::chrono;
        return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
    }

    bool available() const { return current_ && now() < deadline_; }
    quint32 value() const { return available() ? value_ : 0; }

    void invalidate() { clearAt(now()); }

    void expire() {
        // A late timer must still allow samples observed since the deadline.
        if (current_ && now() >= deadline_) clearAt(deadline_);
    }

    void revoke() {
        revoked_ = true;
        invalidate();
    }

signals:
    void changed();

protected:
    // C++-only SITL input. Keep provider injection outside the QML meta-object.
    void sendFixture(const QByteArray& frame) {
        if (!revoked_ && fixtureInput_) fixtureInput_(frame);
    }

    bool publish(quint32 value, uint64_t revision, uint64_t sequence,
                 uint64_t observed, uint64_t deadline) {
        expire();
        const auto time = now();
        if (revoked_ || !revision || sequence <= sequence_ || observed < floor_ ||
            observed > time || time >= deadline || deadline - time > INT64_MAX ||
            revision < revision_ || (revision == revision_ && value != value_))
            return false;
        revision_ = revision;
        sequence_ = sequence;
        floor_ = observed;
        deadline_ = deadline;
        value_ = value;
        current_ = true;
        if (!simulated_) {
            expiry_.setInterval(std::chrono::nanoseconds(deadline - time));
            expiry_.start();
        }
        emit changed();
        return true;
    }

private:
    void clearAt(uint64_t cutoff) {
        expiry_.stop();
        floor_ = std::max(floor_, cutoff);
        if (current_) {
            current_ = false;
            emit changed();
        }
    }

    uint64_t now() const { return simulated_ ? simulated_() : steadyNow(); }

    friend class Registry;
    std::function<void(const QByteArray&)> fixtureInput_;
    const Clock simulated_;
    QChronoTimer expiry_;
    uint64_t revision_ = 0, sequence_ = 0, floor_ = 0, deadline_ = 0;
    quint32 value_ = 0;
    bool current_ = false, revoked_ = false;
};

}  // namespace ivx
