#pragma once

#include "HostModel.h"
#include "../plugins/common/ViewLink.h"
#include <QJSValue>
#include <QTimer>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <optional>

namespace ivx {

// The `model` of a plugin's view (org.ivx.hmi.View/2): what its view node holds.
//
//   state      the plugin's last whole state, with `active` (something of it goes on) and `link` (its own service:
//              well, unset, unsigned, unreachable, refused, or empty). Kept while the plugin is away, when
//              `available` is false: what is shown may be old.
//   link       connecting (no state yet), up, or away; and by the supervisor's word stopped, or failed when it
//              gave the process up: it does not come back by itself
//   call       call(operation, arguments, answer). False: not made (nobody there, 8
//              under way). Otherwise answer(came, reply) is called once; `came` false:
//              nobody knows whether it was done. The state that a call led to is there
//              before its answer.
//
// Nothing is shown of a start of the plugin that has not attached to Core. Within a
// start the higher revision counts; another start only when the state was read.
class NodeModel final : public HostModel, public ViewLink {
    Q_OBJECT
    Q_PROPERTY(QString link READ link NOTIFY changed FINAL)
    Q_PROPERTY(QVariantMap state READ state NOTIFY changed FINAL)
    Q_PROPERTY(quint64 revision READ revision NOTIFY changed FINAL)

public:
    explicit NodeModel(const QString& start) : attached_(start) {}
    ~NodeModel() override { halt(); }

    void attached(const QString& start);
    void halted(const QString& how);  // stopped, failed, or empty: it runs, or nobody knows
    bool available() const override { return !revoked_ && reached_ && !attached_.isEmpty() && latest_.start == attached_; }
    QString link() const { return available() ? "up" : !halted_.isEmpty() ? halted_ : seen_ ? "away" : "connecting"; }
    QVariantMap state() const { return state_; }
    // Something of the plugin goes on, or not. None: not known, its process is away; one that does not come back has ended.
    std::optional<bool> goesOn() const {
        if (!available()) return halted_.isEmpty() ? std::nullopt : std::optional(false);
        const auto said = state_.value("active");
        return said.isValid() ? std::optional(said.toBool()) : std::nullopt;
    }
    const QString& start() const { return latest_.start; }  // of the plugin's process, for tests
    quint64 revision() const { return revision_; }  // of the shown state
    void revoke() override;

    Q_INVOKABLE bool call(const QString& operation, const QVariantMap& arguments = {}, const QJSValue& answer = {});
    using Answer = std::function<void(bool came, const QVariantMap& reply)>;
    bool ask(const QString& operation, const QVariantMap& arguments, Answer answer);  // the same, for IVI Core

    // ViewLink, on the view node's thread.
    void reached(bool yes) override;
    void told(const QString& start, quint64 revision, const QVariantMap& state, bool read) override;
    void answered(quint64 call, bool came, const QVariantMap& answer) override;
    void said(const QString& name, const QString& data) override;
    bool next(ViewCall* call) override;

signals:
    void heard(const QString& name, const QString& data);  // what the plugin tells beside its state, for its page

protected:
    void halt() override;

private:
    static constexpr int Bound = 5000;  // ms; the node's own bounds are shorter
    static constexpr size_t MaxCalls = 8;
    static constexpr int MaxSaid = 64;  // not heard yet; more are dropped, and the page is told to read all again

    struct Told {
        QString start;
        quint64 revision = 0;
        QVariantMap state;
        bool read = false;
    };
    struct Event {
        enum Kind { Reached, State, Answer, Said } kind;
        bool yes = false;  // reached, or came
        quint64 call = 0;
        QVariantMap answer;
        Told told;
        QString name, data;
    };
    struct Waiting {
        Answer answer;
        std::unique_ptr<QTimer> bound;
    };

    void post(Event event);
    void drain();
    bool take(Told next);
    void show();
    void finish(quint64 call, bool came, const QVariantMap& answer);

    // Shared with the node's thread.
    std::mutex mutex_;
    std::deque<Event> inbox_;
    std::deque<ViewCall> calls_;
    bool posted_ = false, closed_ = false;
    int said_ = 0;  // of them in the inbox

    std::map<quint64, Waiting> waiting_;
    quint64 lastCall_ = 0;
    QString attached_, halted_;
    bool reached_ = false, seen_ = false;
    Told latest_;
    QVariantMap state_;
    quint64 revision_ = 0;
};

}  // namespace ivx
