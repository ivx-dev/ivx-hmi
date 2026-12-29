#pragma once

#include "Pane.h"
#include "PresentationHost.h"
#include <QTimer>
#include <chrono>
#include <memory>

namespace ivx::ui {

// Between the shell and the left pane's rules (experience/Pane.h): what the shell sees and what a person asks there goes
// to the rules, their answer to PresentationHost::setPane. Nothing is decided here. A fault of the rules' engine takes the
// pane away, and the shell is as one without it: its plugins open in the middle.
class PaneKeeper {
public:
    PaneKeeper(PresentationHost& host, FeatureModel& features, const QString& rules, double seconds = 10)
        : host_(host), features_(features) {
        safely([&] {
            pane_ = std::make_unique<exp::Pane>(rules.toStdString(),
                [this](const exp::PaneAnswer& a) { host_.setPane(QString::fromStdString(a.feature), PaneSize(a.size), a.now, a.why != "wanted" && !a.feature.empty(), QString::fromStdString(a.middle), QString::fromStdString(a.away)); },
                [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }, seconds);
        });
        if (!pane_) return;
        host_.backAfter(seconds);
        static_assert(int(PaneSize::Folded) == 0 && int(PaneSize::Container) == 1 && int(PaneSize::Over) == 2);
        const auto on = [&](auto signal, auto what) { QObject::connect(&host_, signal, context_.get(), what); };
        on(&PresentationHost::paneAsked, [this](const QString& who) { safely([&] {
            if (pane_->ask(who.toStdString()) == exp::Pane::Where::Middle) host_.open(who);
        }); });
        on(&PresentationHost::viewPut, [this](const QString& view) { safely([&] { pane_->put(view.toStdString()); }); });
        on(&PresentationHost::viewOpened, [this](const QString& view) { safely([&] { pane_->opened(view.toStdString()); }); });
        on(&PresentationHost::paneStep, [this](int by) { safely([&] { pane_->step(by); }); });
        on(&PresentationHost::paneHidden, [this] { safely([&] { pane_->hide(); }); });
        on(&PresentationHost::paneClosed, [this] { safely([&] { pane_->close(); }); });
        on(&PresentationHost::paneTurned, [this] { safely([&] { pane_->turned(); }); });
        on(&PresentationHost::paneUrgent, [this](const QString& who) { safely([&] { pane_->urgent(who.toStdString()); }); });
        on(&PresentationHost::homeAgain, [this] { safely([&] { pane_->home(); }); });
        on(&PresentationHost::viewAgain, [this] { safely([&] { pane_->turned(true); }); });
        on(&PresentationHost::changed, [this] { safely([&] { look(); }); });
        QObject::connect(&features_, &FeatureModel::revisionChanged, context_.get(), [this] { safely([&] { apps(); }); });
        QObject::connect(&clock_, &QTimer::timeout, context_.get(), [this] { safely([&] { pane_->tick(); }); });
        clock_.start(std::min(1000, int(seconds * 100)));
        safely([&] { apps(); look(); });
    }
    bool stands() const { return bool(pane_); }

private:
    void safely(const std::function<void()>& what) {
        if (failed_) return;
        try {
            what();
        } catch (const std::exception& e) {
            failed_ = true;  // pane_ may be below us in the call: it stays, and is asked nothing more
            qWarning("ivx-system-ui: no left pane: %s", e.what());
            context_.reset();
            clock_.stop();
            if (pane_) host_.setPane({}, PaneSize::Folded, true);
        }
    }
    void apps() {
        std::vector<exp::PaneApp> apps;
        for (const auto& app : features_.snapshot().applications)
            if (const auto* pane = app.first("pane"))
                apps.push_back({app.id.toStdString(), pane->returns, pane->parkedOnly, pane->givesWay, app.state != "Disabled" && app.state != "Stopping" && app.state != "Failed", pane->priority});
        pane_->apps(apps);
    }
    void look() {
        const auto& p = host_.projection();
        pane_->car(p.car);
        pane_->call(p.call);
        // The settings have a person's attention as a card has; when they are left it is Home's.
        std::string up = p.settings ? "settings" : "";
        std::vector<std::string> open{"settings"};
        for (const auto& card : p.stack) {
            open.push_back(card.feature);
            if (card.up && up.empty()) up = card.feature;
        }
        pane_->middle(up, open);
    }

    PresentationHost& host_;
    FeatureModel& features_;
    std::unique_ptr<exp::Pane> pane_;
    std::unique_ptr<QObject> context_ = std::make_unique<QObject>();
    QTimer clock_;
    bool failed_ = false;
};

}  // namespace ivx::ui
