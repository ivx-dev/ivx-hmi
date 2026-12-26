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
        if (!full || !app.launcher || app.id == "settings") continue;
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
    if (wish.what != Screen::Wish::Show) {
        const auto was = layout_.pane();
        const int wide = layout_.paneWidth();
        const bool larger = wish.what == Screen::Wish::Larger;
        if (!layout_.paneShown()) return end(Screen::Outcome::NothingThere);
        if (larger && layout_.paneOver() && !layout_.personaExpanded()) return end(Screen::Outcome::AtItsLargest);
        so_ = [this, was, wide, wish, larger] { return wish.what == Screen::Wish::Fold ? !layout_.paneShown() : larger ? layout_.paneWidth() > wide : layout_.paneWidth() < wide || layout_.pane() < was; };
        late_.start(Within);
        if (wish.what == Screen::Wish::Fold) emit host_.paneHidden();
        else if (!host_.step({exp::Window::Left, larger ? exp::Way::Right : exp::Way::Left})) return end(Screen::Outcome::NotSeen);
        return look();
    }
    // As people say it: whatever its case, with an article ("the radio"), an id's hyphen as a space. The name as it stands comes first.
    const auto called = [this](const QString& word) -> QString {
        if (!word.compare("home", Qt::CaseInsensitive)) return "home";
        for (const auto& app : now().apps)
            for (const auto& name : {app.id, app.name, QString(app.id).replace('-', ' ')})
                if (!name.compare(word, Qt::CaseInsensitive)) return app.id;
        return {};
    };
    static const QRegularExpression article("\\A(the|a|an)\\s+", QRegularExpression::CaseInsensitiveOption);
    const auto word = wish.app.simplified();
    auto id = called(word);
    if (id.isEmpty()) id = called(QString(word).remove(article));
    if (id.isEmpty()) return end(Screen::Outcome::NoSuchApp);
    if (stands(id)) return end(Screen::Outcome::Done);
    const auto* app = features_.snapshot().find(id);
    if (const auto* pane = app ? app->first("pane") : nullptr; pane && pane->parkedOnly && host_.projection().car != exp::Car::Parked)
        return end(Screen::Outcome::OnlyParked);
    so_ = [this, id] { return stands(id); };
    late_.start(Within);
    if (id == "home") {
        if (layout_.paneOver()) emit host_.paneStep(-1);
        host_.home();
    } else if (id == "settings") {
        host_.settings();
    } else {
        host_.select(app->first("full")->id);
    }
    look();
}

void ScreenByWord::look() {
    if (auto screen = now(); !(screen == told_)) core_.tellScreen(told_ = std::move(screen));
    if (so_ && so_()) end(Screen::Outcome::Done);
}

void ScreenByWord::end(Screen::Outcome outcome) {
    late_.stop();
    so_ = nullptr;
    if (const auto answer = std::exchange(answer_, nullptr)) answer(outcome, now());
}

}  // namespace ivx::ui
