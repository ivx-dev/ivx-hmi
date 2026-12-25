#include "NodeModel.h"
#include <QJSEngine>
#include <algorithm>

namespace ivx {

// ---- On the view node's thread.

void NodeModel::post(Event event) {
    const std::lock_guard lock(mutex_);
    if (closed_) return;
    // Told faster than Qt draws: only the last of a start is worth keeping.
    if (event.kind == Event::State && !inbox_.empty() && inbox_.back().kind == Event::State &&
        inbox_.back().told.start == event.told.start && inbox_.back().told.revision <= event.told.revision) {
        event.told.read |= inbox_.back().told.read;
        inbox_.pop_back();
    }
    if (event.kind == Event::Said && ++said_ > MaxSaid) {
        inbox_.erase(std::remove_if(inbox_.begin(), inbox_.end(), [](const auto& e) { return e.kind == Event::Said; }), inbox_.end());
        inbox_.push_back({.kind = Event::Said, .name = "up"});
        said_ = 2;
    }
    inbox_.push_back(std::move(event));
    if (!std::exchange(posted_, true)) QMetaObject::invokeMethod(this, &NodeModel::drain, Qt::QueuedConnection);
}

void NodeModel::reached(bool yes) { post({.kind = Event::Reached, .yes = yes}); }

void NodeModel::told(const QString& start, quint64 revision, const QVariantMap& state, bool read) {
    post({.kind = Event::State, .told = {start, revision, state, read}});
}

void NodeModel::answered(quint64 call, bool came, const QVariantMap& answer) {
    post({.kind = Event::Answer, .yes = came, .call = call, .answer = answer});
}

void NodeModel::said(const QString& name, const QString& data) { post({.kind = Event::Said, .name = name, .data = data}); }

bool NodeModel::next(ViewCall* call) {
    const std::lock_guard lock(mutex_);
    if (closed_ || calls_.empty()) return false;
    *call = std::move(calls_.front());
    calls_.pop_front();
    return true;
}

// ---- On the Qt thread.

void NodeModel::drain() {
    const auto guard = dispatch();
    std::deque<Event> events;
    {
        const std::lock_guard lock(mutex_);
        posted_ = false;
        events.swap(inbox_);
        said_ = 0;
    }
    for (auto& e : events) {
        if (revoked_) return;
        if (e.kind == Event::Answer) {
            finish(e.call, e.yes, e.answer);
            continue;
        }
        if (e.kind == Event::Said) {
            if (available()) emit heard(e.name, e.data);
            continue;
        }
        if (e.kind == Event::Reached ? std::exchange(reached_, e.yes) != e.yes : take(std::move(e.told))) show();
    }
}

void NodeModel::halted(const QString& how) {
    const auto guard = dispatch();
    if (!revoked_ && std::exchange(halted_, how) != how) emit changed();
}

bool NodeModel::take(Told next) {
    if (next.start == latest_.start ? next.revision <= latest_.revision : !next.read) return false;
    latest_ = std::move(next);
    return true;
}

void NodeModel::attached(const QString& start) {
    const auto guard = dispatch();
    if (!revoked_ && std::exchange(attached_, start) != start) show();
}

void NodeModel::show() {
    if (!attached_.isEmpty() && latest_.start == attached_) {
        state_ = latest_.state;
        revision_ = latest_.revision;
        seen_ = true;
    }
    emit changed();
}

bool NodeModel::call(const QString& operation, const QVariantMap& arguments, const QJSValue& answer) {
    return ask(operation, arguments, [this, answer](bool came, const QVariantMap& reply) {
        auto* engine = qjsEngine(this);
        if (!engine || !answer.isCallable()) return;
        const auto result = answer.call({QJSValue(came), engine->toScriptValue(reply)});
        if (result.isError()) qWarning("a view's answer function failed: %s", qPrintable(result.toString()));
    });
}

bool NodeModel::ask(const QString& operation, const QVariantMap& arguments, Answer answer) {
    if (!available() || waiting_.size() >= MaxCalls || !wake) return false;
    const auto id = ++lastCall_;
    auto& w = waiting_[id];
    w.answer = std::move(answer);
    w.bound = std::make_unique<QTimer>();
    w.bound->setSingleShot(true);
    connect(w.bound.get(), &QTimer::timeout, this, [this, id] {
        const auto guard = dispatch();
        {
            // Not made yet: it will not be made after its answer was given up.
            const std::lock_guard lock(mutex_);
            calls_.erase(std::remove_if(calls_.begin(), calls_.end(), [id](const auto& c) { return c.id == id; }), calls_.end());
        }
        finish(id, false, {});
    });
    w.bound->start(Bound);
    {
        const std::lock_guard lock(mutex_);
        calls_.push_back({id, operation, arguments});
    }
    wake();
    return true;
}

void NodeModel::finish(quint64 call, bool came, const QVariantMap& reply) {
    const auto at = waiting_.find(call);
    if (at == waiting_.end()) return;  // it was given up
    const auto answer = at->second.answer;
    at->second.bound->stop();
    at->second.bound.release()->deleteLater();  // this may be its own signal
    waiting_.erase(at);
    answer(came, reply);
}

void NodeModel::revoke() {
    if (std::exchange(revoked_, true)) return;
    halt();
    emit changed();
}

void NodeModel::halt() {
    waiting_.clear();
    const std::lock_guard lock(mutex_);
    closed_ = true;
    inbox_.clear();
    calls_.clear();
}

}  // namespace ivx
