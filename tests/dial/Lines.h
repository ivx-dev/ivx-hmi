#pragma once

// dial_host --lines: Offer and Choices with a window, driven by another process (nina-car's own test, EXP-T15): one JSON object a
// line on stdin and on stdout. README.md has the lines. Included by main.cpp, after Presented.

#include <QElapsedTimer>
#include <QSocketNotifier>
#include <QTimer>
#include <algorithm>
#include <cmath>
#include <optional>
#include <unistd.h>

class Lines {
public:
    int run() {
        window_.resize(480, 200);
        window_.show();
        window_.grabWindow();
        clock_.start();
        p_.line = p_.offer.connected();
        p_.choices.profile("");
        QSocketNotifier in(0, QSocketNotifier::Read);
        QObject::connect(&in, &QSocketNotifier::activated, &window_, [&] {
            char some[4096];
            const auto n = ::read(0, some, sizeof some);
            if (n <= 0) return in.setEnabled(false), QCoreApplication::exit(0);
            text_.append(some, n);
            if (busy_) return;  // a touch waits for its press: what follows it waits for that
            busy_ = true;
            for (qsizetype end; (end = text_.indexOf('\n')) >= 0;) {
                const auto line = text_.first(end);
                text_.remove(0, end + 1);
                now();
                take(line);
                show();
            }
            busy_ = false;
        });
        QTimer late;  // a choice's time ends without anybody's line
        QObject::connect(&late, &QTimer::timeout, &window_, [&] { if (!busy_) now(), show(); });
        late.start(20);
        say("ready", true);
        return QCoreApplication::exec();
    }

private:
    using By = ivx::experience::By;
    static void say(const char* what, const QJsonValue& how) {
        std::puts(QJsonDocument(QJsonObject{{what, how}}).toJson(QJsonDocument::Compact).constData());
        std::fflush(stdout);
    }
    static QString q(const std::string& s) { return QString::fromStdString(s); }
    void now() { p_.now = 1000 + uint64_t(clock_.elapsed()); }

    void take(const QByteArray& line) {
        const auto o = QJsonDocument::fromJson(line).object();
        const auto what = o.size() == 1 ? o.begin().key() : QString();
        const auto body = what.isEmpty() ? QJsonValue() : o.begin().value();
        const auto in = body.toObject();
        const auto word = [&](const char* key) { return in[key].toString().toStdString(); };
        const auto ignored = [&](const QString& why) { say("ignored", QJsonObject{{"line", what}, {"reason", why}}); };
        if (what == "view") return view(in, ignored);
        if (what == "decide") return decide(in, ignored);
        if (what == "said" && in["choice"].isString() && in["option"].isString()) return chosen(p_.choices.choose({word("choice"), word("option"), Epoch, By::Voice}), "voice");
        if (what == "touch" && in["option"].isString()) return touch(in["option"].toString());
        if (what == "turn" && body.isDouble() && std::abs(body.toDouble()) <= 100) return p_.choices.mark(body.toInt());
        if (what == "press" && body == QJsonValue(true)) return press();
        if (what == "answered" && in["choice"].isString() && in["option"].isString()) {
            const auto open = p_.choices.open();
            const auto a = p_.choices.answered(open ? open->owner : "", word("choice"), word("option"));
            if (!a.admitted) return ignored(q(a.reason));
            waiting_.reset();
            p_.offer.revoked(a.choice);
            // Her word for any hand is "tapped"; whose it was is known here, when it is the pick that was on its way.
            const bool ours = in["by"] == "tapped" && !by_.isEmpty() && option_ == a.option;
            return say("chosen", QJsonObject{{"choice", q(a.choice)}, {"option", q(a.option)}, {"by", ours ? by_ : in["by"].toString()}});
        }
        if (what == "not_taken" && in["choice"].isString() && in["option"].isString()) {
            const auto open = p_.choices.open();
            const auto a = p_.choices.refused(open ? open->owner : "", word("choice"), word("option"), word("reason"));
            if (!a.carried) return ignored(q(a.reason));
            say("refused", QJsonObject{{"choice", q(a.choice)}, {"option", q(a.option)}, {"by", by_}, {"reason", q(a.reason)}, {"carried", true}});
            by_.clear();
            if (!p_.choices.open()) return;
            again_.number = ++number_;  // it stands: to be pressed once more
            waiting_ = again_;
            return join();
        }
        if (what == "closed" && in["choice"].isString()) {
            const auto open = p_.choices.open();
            if (!open || open->id != word("choice")) return ignored("not the open choice");
            p_.choices.withdraw(open->owner);  // by owner: an older 'closed' would take the newer question away
            waiting_.reset();
            return p_.offer.revoked(open->id);
        }
        ignored("not understood");
    }

    template <class No> void view(const QJsonObject& in, const No& ignored) {
        for (const char* name : {"presentation", "session", "activity", "profile"})
            if (!in[name].isString()) return ignored(QString("no ") + name);
        for (const char* name : {"policy", "revision"})
            if (in[name].toInteger(-1) < 0) return ignored(QString("no ") + name);
        if (!in["options"].isArray()) return ignored("no options");
        for (const auto& one : in["options"].toArray())
            if (one.toObject()["id"].toString().isEmpty()) return ignored("an option has no id");
        const auto v = Presented::viewOf(in, p_.line);
        if (!whose_) {  // the first one's person and policy are the window's
            whose_ = v.of;
            p_.offer.profile(v.of.profile);
            p_.offer.policy(v.of.policy);
            p_.choices.profile(v.of.profile);
        }
        if (v.of.profile != whose_->profile) return ignored("another profile");
        if (v.of.policy != whose_->policy) return ignored("another policy");
        if (!p_.offer.view(v)) return ignored("not newer than the view that is there");
        seen_ = v;
        join();
    }
    // Its line does not say which view it is about, as L8's own does: it is the one with the same options, that is there or comes next.
    template <class No> void decide(const QJsonObject& in, const No& ignored) {
        const auto options = in["options"].toArray();
        if (!in["choice"].isString() || !in["owner"].isString() || !in["options"].isArray() || in["for_ms"].toInteger(-1) < 0) return ignored("needs choice, owner, options, for_ms");
        ivx::experience::Decided d{{}, ++number_, in["choice"].toString().toStdString(), Epoch, p_.now + uint64_t(in["for_ms"].toInteger()), {}};
        for (const auto& one : options) d.options.push_back(one.toString().toStdString());
        if (in.contains("answers") && in["answers"] != "owner") return ignored("answers: only \"owner\"");
        const auto a = p_.choices.offer({d.choice, in["owner"].toString().toStdString(), Epoch, whose_ ? whose_->profile : "", d.until, d.options, in.contains("answers")});
        if (!a.admitted) return say("refused_choice", QJsonObject{{"choice", q(a.choice)}, {"reason", q(a.reason)}});
        say("admitted_choice", QJsonObject{{"choice", q(a.choice)}});
        p_.offer.revoked(choice_);  // the owner's one before it is closed
        waiting_ = again_ = d;
        by_.clear();
        join();
    }
    void join() {
        if (!waiting_ || !seen_) return;
        std::vector<std::string> ids;
        for (const auto& one : seen_->options) ids.push_back(one.id);
        if (ids != waiting_->options) return;
        waiting_->of = seen_->of;
        p_.offer.decided(*waiting_);
        choice_ = waiting_->choice;
        waiting_.reset();
    }

    // A finger on the window, where the option is painted; then its press is waited for, as it goes through the queue.
    void touch(const QString& option) {
        const auto at = p_.shownOptions().indexOf(option);
        if (at < 0) return say("refused", QJsonObject{{"choice", q(shown_)}, {"option", option}, {"by", "touch"}, {"reason", "not painted"}});
        const auto before = p_.answers.size();
        const auto presses = p_.presses;
        const auto point = p_.at(int(at));
        for (const auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent event(type, point, window_.mapToGlobal(point), Qt::LeftButton, type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
            QCoreApplication::sendEvent(&window_, &event);
        }
        if (!QTest::qWaitFor([&] { return p_.presses != presses; }, 2000)) qFatal("the window took no touch");
        if (p_.answers.size() != before) return chosen(p_.answers.back(), "touch");
        say("refused", QJsonObject{{"choice", q(shown_)}, {"option", option}, {"by", "touch"}, {"reason", "not painted"}});
    }
    // The dial's press takes the marked option, and only one that is on the screen.
    void press() {
        const auto marked = p_.choices.marked();
        if (!p_.shownOptions().contains(q(marked))) return say("refused", QJsonObject{{"choice", q(shown_)}, {"option", q(marked)}, {"by", "dial"}, {"reason", "not painted"}});
        chosen(p_.choices.press(), "dial");
    }
    void chosen(const ivx::experience::Admission& a, const char* by) {
        QJsonObject o{{"choice", q(a.choice)}, {"option", q(a.option)}, {"by", by}};
        if (a.carried) {  // its owner answers; until then there is nothing to press, and nothing is chosen
            by_ = by;
            option_ = a.option;
            told_ = p_.carried.size();
            p_.offer.revoked(a.choice);
            return say("carried", o);
        }
        if (!a.admitted) {
            o["reason"] = q(a.reason);
            return say("refused", o);
        }
        say("admitted", o);
        for (; told_ < p_.carried.size(); ++told_) say("carried", QJsonObject{{"choice", q(a.choice)}, {"option", q(a.option)}});
        waiting_.reset();
        p_.offer.revoked(a.choice);  // answered by voice or dial, it is no longer to be touched
    }

    void show() {
        const auto* f = p_.offer.face();
        if ((f ? f->painted : 0) == painted_) return;
        painted_ = f ? f->painted : 0;
        shown_ = f ? choice_ : "";
        p_.paint();
        window_.resize(std::max(480, 110 * int(p_.shownOptions().size())), 200);
        window_.grabWindow();  // painted, before it is said
        if (!f) return say("face", QJsonValue::Null);
        say("face", QJsonObject{{"choice", q(shown_)}, {"painted", qint64(painted_)}, {"options", QJsonArray::fromStringList(p_.shownOptions())}});
    }

    static constexpr uint64_t Epoch = 7;  // Presented's
    QQuickWindow window_;
    Presented p_{window_.contentItem(), {}};
    QElapsedTimer clock_;
    QByteArray text_;
    bool busy_ = false;
    std::optional<ivx::experience::Subject> whose_;
    std::optional<ivx::experience::View> seen_;
    std::optional<ivx::experience::Decided> waiting_;  // it was before its view
    ivx::experience::Decided again_;                   // the last one, for a pick that its owner did not take
    std::string option_;                               // the carried one
    QString by_;                                       // whose hand the carried one is
    std::string choice_, shown_;                       // of the decision that Offer has; of the face that is painted
    uint64_t number_ = 0, painted_ = 0;
    size_t told_ = 0;
};
