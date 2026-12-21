#pragma once

#include <QChronoTimer>
#include <QObject>
#include <QScopeGuard>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>

namespace ivx {

// One scoped projection on the Qt thread. For a simulated clock the driver
// calls expire() as it advances time. Live timers use steady_clock throughout.
class SnapshotModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed FINAL)
    Q_PROPERTY(quint32 value READ value NOTIFY changed FINAL)

    // A queued callback alone can run inside a nested Qt event loop. Post
    // teardown only after the outermost protected call has returned.
    auto dispatch() {
        ++dispatchDepth_;
        return qScopeGuard([this] {
            if (--dispatchDepth_ == 0 && onIdle_) std::exchange(onIdle_, {})();
        });
    }

    void retire(std::function<void()> schedule) {
        revoked_ = true;
        current_ = false;  // Registry already notified Stopping. No teardown signals.
        expiry_.stop();
        if (dispatchDepth_) onIdle_ = std::move(schedule);
        else schedule();
    }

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

    bool available() const { return !revoked_ && current_ && now() < deadline_; }
    quint32 value() const { return available() ? value_ : 0; }

    void invalidate() {
        const auto guard = dispatch();
        clearAt(now());
    }

    void expire() {
        const auto guard = dispatch();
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
        const auto guard = dispatch();
        if (!revoked_ && fixtureInput_) fixtureInput_(frame);
    }

    // A negative observation consumes its position in the same stream. It
    // does not supply a value, even if the protobuf carries a default zero.
    bool publish(std::optional<quint32> value, uint64_t revision, uint64_t sequence,
                 uint64_t observed, uint64_t deadline) {
        const auto guard = dispatch();
        expire();
        const auto time = now();
        if (revoked_ || !revision || sequence <= sequence_ || observed < floor_ ||
            observed > time || time >= deadline || deadline - time > INT64_MAX ||
            revision < revision_ || (value && revision == valueRevision_ && *value != value_))
            return false;
        revision_ = revision;
        sequence_ = sequence;
        floor_ = observed;
        if (!value) {
            clearAt(observed);
            return false;
        }
        deadline_ = deadline;
        valueRevision_ = revision;
        value_ = *value;
        current_ = true;
        if (!simulated_) {
            expiry_.setInterval(std::chrono::nanoseconds(deadline - time));
            expiry_.start();
        }
        emit changed();
        return !revoked_;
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
    int dispatchDepth_ = 0;
    std::function<void()> onIdle_;
    std::function<void(const QByteArray&)> fixtureInput_;
    const Clock simulated_;
    QChronoTimer expiry_;
    uint64_t revision_ = 0, valueRevision_ = 0, sequence_ = 0, floor_ = 0, deadline_ = 0;
    quint32 value_ = 0;
    bool current_ = false, revoked_ = false;
};

}  // namespace ivx
