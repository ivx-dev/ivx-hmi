#include "ScreenByWord.h"

#include <QRegularExpression>
#include <utility>

namespace ivx::ui {

ScreenByWord::ScreenByWord(Registry& core, PresentationHost& host, FeatureModel& features, LayoutManager& layout)
    : core_(core), host_(host), features_(features), layout_(layout) {
    late_.setSingleShot(true);
    connect(&late_, &QTimer::timeout, this, [this] { end(Screen::Outcome::NotSeen); });
    connect(&host_, &PresentationHost::changed, this, [this] { look(); });
    connect(&layout_, &LayoutManager::changed, this, [this] { look(); });
    connect(&features_, &FeatureModel::revisionChanged, this, [this] { look(); });
    core_.screenAsked = [this](const Screen::Wish& wish, Screen::Answer answer) { ask(wish, std::move(answer)); };
    look();
}

Screen ScreenByWord::now() const {
    using Place = Screen::Place;
    Screen out;
    // Under the largest pane the middle keeps its place, and nobody sees it.
    out.home = host_.mode() == "home" && !layout_.paneOver();
    for (const auto& app : features_.snapshot().applications) {
        const auto* full = app.first("full");
        // One without a button in the bar is reached as one of another's views, or by its card on Home.
        if (!full || (!app.launcher && app.viewOf.isEmpty() && !app.first("card")) || app.id == "settings") continue;
        auto place = Place::Nowhere;
        if (host_.pane() == app.id)
            place = layout_.paneOver() ? Place::LeftLarge : layout_.paneShown() ? Place::Left : Place::LeftFolded;
        else if (host_.active() == full->id && !layout_.paneOver())
            place = Place::Middle;
        out.apps.push_back({app.id, app.name, place});
    }
    out.apps.push_back({"settings", "Settings", host_.mode() == "settings" && !layout_.paneOver() ? Place::Middle : Place::Nowhere});
    return out;
}

// What it shows comes and goes (Visits.h) and is not there now: its page would be an empty one.
bool ScreenByWord::gone(const QString& app) const {
    const auto visit = core_.visit(app);
    return visit && !visit->number;
}

bool ScreenByWord::stands(const QString& id) const {
    const auto screen = now();
    if (id == "home") return screen.home;
    for (const auto& app : screen.apps)
        if (app.id == id) return app.place != Screen::Place::Nowhere && app.place != Screen::Place::LeftFolded;
    return false;
}

void ScreenByWord::ask(const Screen::Wish& wish, Screen::Answer answer) {
    if (so_) end(Screen::Outcome::NotSeen);  // a newer word
    answer_ = std::move(answer);
    if (wish.what == Screen::Wish::Attend) return attend(wish);
    if (wish.what != Screen::Wish::Show) {
        const auto was = layout_.pane();
        const int wide = layout_.paneWidth();
        const bool larger = wish.what == Screen::Wish::Larger;
        if (!layout_.paneShown()) return end(Screen::Outcome::NothingThere);
        if (larger && layout_.paneOver() && !layout_.personaExpanded()) return end(Screen::Outcome::AtItsLargest);
        so_ = [this, was, wide, wish, larger, who = host_.pane()] { return wish.what == Screen::Wish::Fold ? !layout_.paneShown() : larger ? layout_.paneWidth() > wide || (host_.pane() != who && host_.mode() == "full") : layout_.paneWidth() < wide || layout_.pane() < was; };
        late_.start(Within);
        if (wish.what == Screen::Wish::Fold) emit host_.paneHidden();
        else if (!host_.step({exp::Window::Left, larger ? exp::Way::Right : exp::Way::Left})) return end(Screen::Outcome::NotSeen);
        return look();
    }
    // As people say it: whatever its case, with an article ("the radio"), an id's hyphen as a space. The name as it stands comes first.
    // A plugin's name opens it as its launcher does; a node's of its menu (IVX-HMI-VIEW), "the calendar", "the week", opens it as its button.
    struct Called {
        QString id, view;  // the plugin, and of its views the one named, else what a press on its launcher opens
    };
    const auto said = [](const QString& word, const QString& id, const QString& name) {
        for (const auto& one : {id, name, QString(id).replace('-', ' ')})
            if (!one.compare(word, Qt::CaseInsensitive)) return true;
        return false;
    };
    const auto called = [this, &said](const QString& word) -> Called {
        if (!word.compare("home", Qt::CaseInsensitive)) return {"home"};
        for (const auto& app : now().apps)
            if (said(word, app.id, app.name)) {
                const auto* own = features_.snapshot().find(app.id);
                return {app.id, own && app.id != "settings" ? own->defaultView : QString()};  // the settings by their name: as they were left
            }
        for (const auto& app : features_.snapshot().applications)
            for (const auto& v : app.views)
                if (said(word, v.id, v.name))
                    if (const auto* owner = features_.snapshot().owner(v.presentation)) return {owner == features_.snapshot().settings() ? QString("settings") : owner->id, v.view.isEmpty() ? QString() : owner->opening(v.view)};
        return {};
    };
    static const QRegularExpression article("\\A(the|a|an)\\s+", QRegularExpression::CaseInsensitiveOption);
    const auto word = wish.app.simplified();
    auto call = called(word);
    if (call.id.isEmpty()) call = called(QString(word).remove(article));
    const auto id = call.id, view = call.view;
    if (id.isEmpty()) return end(Screen::Outcome::NoSuchApp);
    if (gone(id)) return end(Screen::Outcome::NothingThere);
    shown_.start();
    showed_ = id;
    const auto* paged = features_.snapshot().settings();  // whose menu the settings have
    const auto whose = id == "settings" && paged ? paged->id : id;
    const auto there = [this, id, whose, view] { return stands(id) && (id == "home" || (id == "settings" && view.isEmpty()) || host_.view(whose) == view); };
    if (there()) return end(Screen::Outcome::Done);
    const auto* app = features_.snapshot().find(id);
    if (const auto* pane = app ? app->first("pane") : nullptr; pane && pane->parkedOnly && host_.projection().car != exp::Car::Parked)
        return end(Screen::Outcome::OnlyParked);
    so_ = there;
    late_.start(Within);
    if (id == "home") {
        if (layout_.paneOver()) emit host_.paneStep(-1);
        host_.home();
    } else if (id == "settings") {
        view.isEmpty() ? host_.settings() : host_.settingsView(view, "gear");
    } else {
        host_.select(app->first("full")->id, "launcher", view);
    }
    look();
}

void ScreenByWord::attend(const Screen::Wish& wish) {
    const auto* app = features_.snapshot().find(wish.app);
    const auto* full = app ? app->first("full") : nullptr;
    // A path that its menu does not have is its page as it stands, and so is none.
    const auto view = full && app->hasView(wish.view) ? app->opening(wish.view) : QString();
    const auto who = view.isEmpty() ? wish.app : wish.app + "/" + view;
    const auto stays = [&](const char* why, Screen::Outcome outcome = Screen::Outcome::Stays) {
        qInfo("ivx-system-ui: attention: not %s, after %s: %s", qPrintable(who), qPrintable(wish.cause), why);
        end(outcome);
    };
    if (!full) return stays("it has no page", Screen::Outcome::NoSuchApp);
    if (gone(wish.app)) return stays("nobody is there for it to show", Screen::Outcome::NothingThere);
    const auto* pane = app->first("pane");
    if (host_.projection().call) return stays("a call has the screen");
    if (typing()) return stays("the person types");
    if (host_.touchedWithin(wish.spokenMs)) return stays("the person touched the screen after they spoke");
    if (shown_.isValid() && shown_.elapsed() < wish.spokenMs && showed_ != wish.app) return stays("she was asked to show something else");
    if (pane && pane->parkedOnly && host_.projection().car != exp::Car::Parked) return stays("only while the car is parked", Screen::Outcome::OnlyParked);
    const auto there = [this, id = wish.app, view] { return stands(id) && (view.isEmpty() || host_.view(id) == view); };
    if (there()) return stays("it is there already", Screen::Outcome::Done);
    follows_ = who + ", after " + wish.cause;
    so_ = there;
    late_.start(Within);
    host_.select(full->id, "nina", view.isEmpty() && (host_.active() == full->id || host_.pane() == wish.app) ? host_.view(wish.app) : view);
    look();
}

void ScreenByWord::look() {
    if (auto screen = now(); !(screen == told_)) core_.tellScreen(told_ = std::move(screen));
    if (so_ && so_()) end(Screen::Outcome::Done);
}

void ScreenByWord::end(Screen::Outcome outcome) {
    late_.stop();
    so_ = nullptr;
    if (const auto what = std::exchange(follows_, {}); !what.isEmpty())
        qInfo("ivx-system-ui: attention: %s%s", qPrintable(what), outcome == Screen::Outcome::Done ? "" : ": it did not come up");
    if (const auto answer = std::exchange(answer_, nullptr)) answer(outcome, now());
}

}  // namespace ivx::ui
