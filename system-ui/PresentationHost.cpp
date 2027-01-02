#include "PresentationHost.h"
#include "HomeColumn.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QInputMethod>
#include <QTouchEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QPointerEvent>
#include <QQuickWindow>
#include <algorithm>
#include <utility>

namespace ivx::ui {

using State = Registry::State;

PresentationHost::PresentationHost(Registry& registry, FeatureModel& features, LayoutManager& layout,
                                   exp::Experience& experience, Binding binding)
    : registry_(registry), features_(features), layout_(layout), experience_(&experience),
      binding_(std::move(binding)) {
    experience_->connect([this](const exp::Decision& d) { onDecision(d); },
                         [this](const exp::Projection& p) { project(p); });
    // After the model (connected to Core first), so the snapshot is current here.
    connect(&features_, &FeatureModel::revisionChanged, this, &PresentationHost::sync);
    connect(&registry_, &Registry::carChanged, this, &PresentationHost::sync);
    connect(&registry_, &Registry::leaving, this, [this](const QString& id) { if (id == shownFeature_ && mode() == "full") replaced_ = id; });
    connect(&registry_, &Registry::back, this, [this](const QString& id) {
        if (std::exchange(replaced_, id == replaced_ ? QString() : replaced_) != id || mode() != "home") return;  // the person went elsewhere meanwhile
        if (const auto* app = features_.snapshot().find(id))
            if (const auto* full = app->first("full")) select(full->id, "system", app->hasView(views_.value(id)) ? views_.value(id) : QString());
    });
    // A page asks for a node of its own menu (HostModel::askView): only one whose page is up, in the middle or at the left, or the settings' while they are; only a node of its tree;
    // the menu and the page's `view` then move together, as by the node's button.
    connect(&registry_, &Registry::viewAsked, this, [this](const QString& id, const QString& view) {
        const auto* app = features_.snapshot().find(id);
        const bool ofSettings = app && app == features_.snapshot().settings();
        if (ofSettings ? mode() != "settings" : !(id == shownFeature_ && fullItem_ && mode() == "full") && !(id == paneFeature_ && paneItem_ && paneSize_ != PaneSize::Folded)) return;
        if (!app || view.isEmpty() || !app->hasView(view)) return;
        choose(id, app->opening(view));
    });
    connect(&clock_, &QTimer::timeout, this, [this] { experience_->tick(); });
    clock_.start(1000);
    sync();
}

void PresentationHost::rebind(exp::Experience& experience) {
    presenting_.reset();
    persona_.reset();
    awaitingPersona_.reset();
    experience_ = &experience;
    experience_->connect([this](const exp::Decision& d) { onDecision(d); },
                         [this](const exp::Projection& p) { project(p); });
    sync();
    home("system");
}

void PresentationHost::attach(QQuickItem* root) {
    layout_.attach(root);
    // Before every filter of the window itself: Qt's layer for popups, which the on-screen keyboard brings, keeps a press for itself.
    window_ = root->window();
    if (window_) QCoreApplication::instance()->installEventFilter(this);
    layout_.measure();
    homeSlot_ = find(root, "home");
    fullSlot_ = find(root, "fullSlot");
    pane_ = find(root, "pane");
    homeCards_ = find(root, "home.cards");
    settingsSlot_ = find(root, "settings");
    settingsCards_ = find(root, "settings.cards");
    signs_ = {find(root, "orb"), find(root, "pane.nina")};
    swipe_ = std::make_unique<Swipe>(qobject_cast<QQuickWindow*>(window_), [this](QPointF at) { return windowAt(at); },
        [this](int window, int to) { step({exp::Window(window), to > 0 ? exp::Way::Right : exp::Way::Left}); });
    // While Nina is small nothing but her sign is hers, and two fingers do not both find room on it.
    swipe_->between = [this](int a, int b) { return !layout_.personaExpanded() && (a == int(exp::Window::Nina) || b == int(exp::Window::Nina)) ? int(exp::Window::Nina) : -1; };
    for (QQuickItem* cards : {homeCards_.data(), settingsCards_.data()}) {
        if (!cards) continue;
        connect(cards, &QQuickItem::widthChanged, this, &PresentationHost::arrange);
        for (auto* own : cards->childItems())
            connect(own, &QQuickItem::implicitHeightChanged, this, &PresentationHost::arrange, Qt::QueuedConnection);
    }
    connect(&layout_, &LayoutManager::changed, this, &PresentationHost::schedule);     // Nina small or not: a view's room
    connect(&layout_, &LayoutManager::changed, this, [this] {
        emit sizesChanged();
    });
    connect(this, &PresentationHost::changed, this, &PresentationHost::sizesChanged);
    for (const auto grown : {&QQuickItem::widthChanged, &QQuickItem::heightChanged})
        connect(root, grown, this, [this] { if (persona_) schedule(); });
    if (settingsSlot_) connect(settingsSlot_, &QQuickItem::heightChanged, this, &PresentationHost::arrange);
    schedule();
}

// Why something was not shown is for the log: the person sees the tab that says "failed".
void PresentationHost::project(const exp::Projection& p) {
    if (!p.status.empty() && p.status != projection_.status) qInfo("ivx-system-ui: %s", p.status.c_str());
    projection_ = p;
    // Its page was opened from its settings and is another now: the bar's Settings is as ever. While it is on its way it holds.
    if (!settingsOf_.isEmpty() && p.pendingTarget.empty() && p.appliedValid) {
        const auto* of = features_.snapshot().owner(QString::fromStdString(p.applied));
        if (!of || of->id != settingsOf_) settingsOf_.clear();
    }
    registry_.allowTyping(p.text);
    emit changed();
}

// ---- Intents.

void PresentationHost::submit(exp::Intent intent) {
    intent.request = ++requests_;
    intent.epoch = projection_.epoch;
    intent.record = projection_.record;
    experience_->submit(intent);
}

bool PresentationHost::ruled() const { return isSignalConnected(QMetaMethod::fromSignal(&PresentationHost::paneAsked)); }

// Where a plugin would like to open (IVX-HMI 20.11c) is read here, once, from its manifest: with a presentation for the pane at the left,
// else in the middle with all that is free there. One that is open in the middle comes up where it is, but for what returns to the
// pane by itself.
void PresentationHost::select(const QString& presentation, const QString& origin, const QString& view) {
    // Its page is told at once which view to show: what is up already is not selected again, and one that is not is told
    // again when it is shown.
    if (const auto* app = features_.snapshot().owner(presentation); app && app->first("full") && app->first("full")->id == presentation)
        choose(app->id, app->opening(view));
    if (ruled())
        for (const auto& app : features_.snapshot().applications) {
            const auto* full = app.first("full");
            if (!full || full->id != presentation) continue;
            const auto card = std::find_if(projection_.stack.begin(), projection_.stack.end(), [&](const auto& c) { return c.feature == app.id.toStdString(); });
            const auto* pane = app.first("pane");
            if (pane && pane->parkedOnly && projection_.car != exp::Car::Parked) return;  // it is not brought up by its card or tab either
            const bool wide = pane && pane->full && app.id != paneFeature_;  // it has the left window by a swipe alone, and keeps it then
            if (pane && !wide && (pane->returns || card == projection_.stack.end())) return emit paneAsked(app.id);
            if ((!pane || wide) && !(card != projection_.stack.end() && card->up)) emit viewOpened(app.id);
            break;
        }
    submit({0, origin.toStdString(), exp::IntentKind::Select, presentation.toStdString(), true, 0});
}

void PresentationHost::open(const QString& feature, const QString& view) {
    const auto* app = features_.snapshot().find(feature);
    if (app) choose(feature, app->opening(view));
    if (const auto* full = app ? app->first("full") : nullptr) submit({0, "launcher", exp::IntentKind::Select, full->id.toStdString(), true, 0});
}

std::optional<QString> PresentationHost::up() const {
    if (!projection_.appliedValid || projection_.pending || !projection_.pendingTarget.empty()) return std::nullopt;
    const auto* app = features_.snapshot().owner(QString::fromStdString(projection_.applied));
    return projection_.settings ? QString("settings") : app ? app->id : QString();
}

bool PresentationHost::mayCome() const {
    const auto now = up();
    return now && *now != "settings" && !projection_.call && !down_ && !registry_.holds(*now);
}

void PresentationHost::claim(const QString& feature, const QString& id, bool ended) {
    const auto* app = features_.snapshot().find(feature);
    if (!ended && app) {
        choose(feature, app->defaultView);
        if (ruled() && !app->first("pane")) emit viewOpened(feature);  // as one that is opened: the left window makes room
    }
    experience_->claim({id.toStdString(), 1, projection_.epoch, feature.toStdString(), {}, "visit", ended});
}

void PresentationHost::back(const QString& feature, const QString& before) {
    const auto* app = features_.snapshot().find(feature);
    const auto* full = app ? app->first("full") : nullptr;
    if (!full) return;
    if (up() != feature) return close(full->id, "system");  // open behind another: it is no open card any more
    if (before == "settings") return settings({}, "system");
    for (const auto& card : projection_.stack)
        if (!before.isEmpty() && before != feature && card.feature == before.toStdString()) return select(QString::fromStdString(card.presentation), "glyph", view(before));
    close(full->id, "system");
}

void PresentationHost::configure(const QString& feature, const QString& view) {
    const auto* app = features_.snapshot().find(feature);
    if (!app || !app->first("full") || !app->hasView(view)) return;
    open(feature, view);
    settingsOf_ = feature;
    emit changed();
}

void PresentationHost::choose(const QString& feature, const QString& view) {
    registry_.showView(feature, view);
    if (views_.value(feature) == view) return;
    views_[feature] = view;
    emit changed();
}

QVariantMap PresentationHost::views() const {
    QVariantMap out;
    for (auto v = views_.cbegin(); v != views_.cend(); ++v) out.insert(v.key(), v.value());
    return out;
}

void PresentationHost::home(const QString& origin) {
    if (origin != "system" && projection_.appliedValid && !projection_.settings && std::none_of(projection_.stack.begin(), projection_.stack.end(), [](const auto& card) { return card.up; }))
        emit homeAgain();
    submit({0, origin.toStdString(), exp::IntentKind::Home, {}, true, 0});
}

void PresentationHost::next(const QString& origin) {
    submit({0, origin.toStdString(), exp::IntentKind::Next, {}, true, 0});
}

void PresentationHost::previous(const QString& origin) {
    submit({0, origin.toStdString(), exp::IntentKind::Previous, {}, true, 0});
}

void PresentationHost::dock(const QString& origin) {
    submit({0, origin.toStdString(), exp::IntentKind::Dock, {}, true, 0});
}

void PresentationHost::close(const QString& presentation, const QString& origin) {
    const auto* of = features_.snapshot().owner(presentation.isEmpty() ? active() : presentation);
    if (!settingsOf_.isEmpty() && of && of->id == settingsOf_ && mode() == "full")
        return settings(settingsOf_, "settings");  // where it was opened from
    submit({0, origin.toStdString(), exp::IntentKind::Close, presentation.toStdString(), true, 0});
}

void PresentationHost::settings(const QString& feature, const QString& origin) {
    if (feature.isEmpty() && origin == "launcher" && !settingsOf_.isEmpty()) return settings(settingsOf_, "settings");  // back to where the page was opened from
    // The bar's button opens the menu's first node, as of any launcher; whoever else asks finds them as they were left.
    if (const auto* app = features_.snapshot().settings(); app && feature.isEmpty() && origin == "launcher") choose(app->id, app->defaultView);
    submit({0, origin.toStdString(), exp::IntentKind::Settings, feature.toStdString(), true, 0});
}

void PresentationHost::settingsView(const QString& view, const QString& origin) {
    if (const auto* app = features_.snapshot().settings()) choose(app->id, app->opening(view));
    if (mode() != "settings" || !projection_.pendingTarget.empty()) submit({0, origin.toStdString(), exp::IntentKind::Settings, {}, true, 0});
}

QVariantList PresentationHost::stack() const {
    QVariantList cards;
    for (const auto& c : projection_.stack)
        cards.append(QVariantMap{{"feature", QString::fromStdString(c.feature)},
                                 {"presentation", QString::fromStdString(c.presentation)}, {"nina", c.nina}, {"up", c.up}});
    return cards;
}

void PresentationHost::use() {
    if (fullSlot_ && fullSlot_->isVisible()) experience_->use(shownFeature_.toStdString());
}

namespace {
void addControls(const QQuickItem* in, QList<QQuickItem*>& out) {
    for (auto* child : in->childItems()) {
        if (!child->isVisible()) continue;
        if (child->metaObject()->indexOfMethod("use()") >= 0) out << child;
        else addControls(child, out);
    }
}
}  // namespace

namespace {
// What is in a frame, if it is a page that can be told of the dials (ivi-core/web/Page.qml).
QQuickItem* pageIn(const QQuickItem* frame) {
    auto* content = frame ? frame->property("content").value<QQuickItem*>() : nullptr;
    return content && content->metaObject()->indexOfProperty("dials") >= 0 ? content : nullptr;
}
// A page of the settings that has all the room and scrolls by itself: Nina Live's own.
QQuickItem* wholePage(const QQuickItem* frame) {
    auto* page = pageIn(frame);
    return page && page->property("whole").toBool() ? page : nullptr;
}
void tellDial(QQuickItem* page, const QString& which, int by = 0) {
    QMetaObject::invokeMethod(page, "dial", Q_ARG(QString, which), Q_ARG(int, by));
}
}  // namespace

QQuickItem* PresentationHost::dialled() const {
    const auto asks = [](QQuickItem* page) { return page && page->property("dials").toBool() ? page : nullptr; };
    if (fullSlot_ && fullSlot_->isVisible()) return asks(pageIn(fullItem_));
    if (!settingsSlot_ || !settingsSlot_->isVisible()) return nullptr;
    if (auto* page = inside_ ? pageIn(settingsCard_) : nullptr) return page;
    for (const auto& frame : settings_)
        if (auto* page = asks(pageIn(frame))) return page;
    return nullptr;
}

QString PresentationHost::dialsOf() const {
    const auto* page = dialled();
    if (!page || !page->property("dials").toBool()) return {};
    if (fullSlot_ && fullSlot_->isVisible()) return shownFeature_;
    for (auto at = settings_.cbegin(); at != settings_.cend(); ++at)
        if (pageIn(at.value()) == page) return at.key();
    return {};
}

QString PresentationHost::markedOf() const {
    if (!settingsSlot_ || !settingsSlot_->isVisible()) return marked() ? marked_ : QString();
    return settingsCard_ ? settings_.key(settingsCard_) : QString();
}

bool PresentationHost::toPage(Dial event) {
    auto* page = dialled();
    const bool both = page && page->property("dials").toBool();
    if (!page || (!both && (event == Dial::LeftBack || event == Dial::LeftForward || event == Dial::RightPressed))) return false;
    if (!both && event != Dial::LeftPressed) {  // past the page's last place, or its first: to the card beside it, if there is one
        const int by = event == Dial::RightForward ? 1 : -1;
        const auto rest = page->property("rest").toPointF();
        if ((by > 0 ? rest.y() : rest.x()) < 1) {
            inside_ = false;
            const auto stops = settingsStops();
            const auto to = stops.indexOf(settingsCard_.data()) + by;
            inside_ = true;
            if (to < 0 || to >= stops.size()) return true;
            leaveMarked();
            return false;
        }
    }
    const bool left = event == Dial::LeftBack || event == Dial::LeftPressed || event == Dial::LeftForward;
    const int by = event == Dial::LeftBack || event == Dial::RightBack ? -1 : event == Dial::LeftForward || event == Dial::RightForward ? 1 : 0;
    tellDial(page, left ? "left" : "right", by);
    return true;
}

// What the right dial goes through on the settings page, in the order it is read in.
QList<QQuickItem*> PresentationHost::settingsStops() const {
    QList<QQuickItem*> out;
    if (inside_ && settingsCard_) {
        addControls(settingsCard_, out);
    } else {
        for (auto* card : settingsCards_->childItems())
            if (card->isVisible() && card->height() > 0) out << card;
    }
    const auto at = [&](const QQuickItem* item) { return item->mapRectToItem(settingsCards_, QRectF({}, item->size())).center(); };
    std::stable_sort(out.begin(), out.end(), [&](const auto* a, const auto* b) {
        const auto p = at(a), q = at(b);
        return std::abs(p.y() - q.y()) > 4 ? p.y() < q.y() : p.x() < q.x();
    });
    return out;
}

QQuickItem* PresentationHost::marked() const {
    if (!settingsSlot_ || !settingsSlot_->isVisible()) return cards_.value(marked_);
    return inside_ && control_ ? control_ : settingsCard_;
}

QRectF PresentationHost::markedAt() const {
    if (settingsSlot_ && settingsSlot_->isVisible() && wholePage(settingsCard_)) return {};  // it is all that is there
    if (const auto* page = settingsSlot_ && settingsSlot_->isVisible() ? dialled() : nullptr)
        if (const auto at = page->property("mark").toRectF(); !at.isEmpty()) return page->mapRectToItem(settingsCards_, at);
    const auto* item = marked();
    if (!item) return {};
    const auto at = item->mapRectToItem(item->parentItem() == homeCards_ ? homeCards_ : settingsCards_, QRectF({}, item->size()));
    return item == control_ ? at.adjusted(-6, -6, 6, 6) : at;  // around a control, not over it
}

void PresentationHost::mark(int by) {
    if (settingsSlot_ && settingsSlot_->isVisible()) {
        const auto stops = settingsStops();
        if (stops.isEmpty()) return unmark();
        const auto at = stops.indexOf(marked());
        auto* now = stops[at < 0 ? 0 : std::clamp<qsizetype>(at + by, 0, stops.size() - 1)];
        (inside_ ? control_ : settingsCard_) = now;
        if (auto* page = inside_ ? nullptr : pageIn(now)) {  // its places are among the cards
            inside_ = true;
            control_ = nullptr;
            tellDial(page, "in", by);
        }
        emit markedChanged();
        return;
    }
    QStringList cards;
    for (const auto& app : features_.snapshot().applications)
        if (app.first("full") && cards_.value(app.id) && !away(app) && !cards_.value(app.id)->property("nothing").toBool()) cards << app.id;
    if (cards.isEmpty()) return unmark();
    const auto at = cards.indexOf(marked_);
    marked_ = cards[at < 0 ? 0 : std::clamp<qsizetype>(at + by, 0, cards.size() - 1)];
    emit markedChanged();
}

void PresentationHost::unmark() {
    if (auto* page = inside_ ? pageIn(settingsCard_) : nullptr) tellDial(page, "out");
    marked_.clear();
    settingsCard_ = control_ = nullptr;
    inside_ = false;
    emit markedChanged();
}

void PresentationHost::expandMarked() {
    if (settingsSlot_ && settingsSlot_->isVisible()) {
        if (inside_ && control_) {
            if (control_->isVisible() && control_->isEnabled()) QMetaObject::invokeMethod(control_, "use");
            return;
        }
        inside_ = settingsCard_;
        if (auto* page = pageIn(settingsCard_)) {
            control_ = nullptr;
            tellDial(page, "in");
            emit markedChanged();
            return;
        }
        const auto stops = settingsStops();
        inside_ = inside_ && !stops.isEmpty();
        control_ = inside_ ? stops.first() : nullptr;
        emit markedChanged();
        return;
    }
    const auto* app = features_.snapshot().find(marked_);
    if (const auto* full = app && marked() ? app->first("full") : nullptr) select(full->id, "card");
}

bool PresentationHost::leaveMarked() {
    if (!inside_) return false;
    auto* page = pageIn(settingsCard_);
    if (page) tellDial(page, "out");
    inside_ = false;
    control_ = nullptr;
    emit markedChanged();
    return !page;  // there was no going into it
}

// Whose is a point of our window. Nina's sign while she is small is hers, and a little around it: a hand is no needle.
int PresentationHost::windowAt(QPointF point) const {
    for (const auto& orb : signs_)
        if (!layout_.personaExpanded() && orb && orb->isVisible() && orb->boundingRect().adjusted(-16, -16, 16, 16).contains(orb->mapFromScene(point)))
            return int(exp::Window::Nina);
    const auto space = exp::space({int(layout_.pane()), layout_.personaExpanded()}, LayoutManager::Width, LayoutManager::PersonaWidth);
    return int(point.x() < space.left.width ? exp::Window::Left : point.x() < space.nina.x ? exp::Window::Middle : exp::Window::Nina);
}

// Whether a point is in a slot of the middle.
bool PresentationHost::within(const QQuickItem* slot, QPointF point) const {
    return slot->boundingRect().contains(slot->mapFromScene(point));
}

// Whether a finger is down, and where it came down.
void PresentationHost::fingers(QEvent* event) {
    switch (event->type()) {
    case QEvent::TouchBegin:
    case QEvent::MouseButtonPress:
        down_ = true;
        if (!paneFeature_.isEmpty() && !layout_.paneOver())
            for (auto* slot : {homeSlot_.data(), fullSlot_.data(), settingsSlot_.data()})
                if (slot && slot->isVisible() && within(slot, static_cast<QPointerEvent*>(event)->points().first().position()))
                    return emit paneTurned();
        break;
    case QEvent::MouseMove:
        if (static_cast<QMouseEvent*>(event)->buttons()) break;
        [[fallthrough]];  // its release went elsewhere
    case QEvent::TouchEnd:
    case QEvent::TouchCancel:
    case QEvent::MouseButtonRelease:
        down_ = false;
        QTimer::singleShot(0, this, [this] {
            if (down_) return;
            layPane();
            if (persona_ || presenting_) schedule();
        });
        break;
    default:
        break;
    }
}

bool PresentationHost::eventFilter(QObject* to, QEvent* event) {
    if (to != window_) return false;
    if (event->isPointerEvent() && static_cast<QPointerEvent*>(event)->isBeginEvent()) touched();
    // The on-screen keyboard is over the page: a key is no touch of what is under it, but a use of the card that is typed in.
    if (event->isPointerEvent() && !down_) {
        const auto* keys = QGuiApplication::inputMethod();
        const auto& points = static_cast<QPointerEvent*>(event)->points();
        if (keys->isVisible() && !points.isEmpty() && keys->keyboardRectangle().contains(points.first().position())) {
            if (static_cast<QPointerEvent*>(event)->isBeginEvent()) use();
            return false;
        }
        // Whoever turns to something else is done with the field; in a page, the page says so itself.
        const auto* field = qobject_cast<QQuickItem*>(QGuiApplication::focusObject());
        if (keys->isVisible() && !points.isEmpty() && static_cast<QPointerEvent*>(event)->isBeginEvent() && !(field && field->contains(field->mapFromScene(points.first().position()))))
            QGuiApplication::inputMethod()->hide();
    }
    if (!swipe_->telling()) fingers(event);
    if (swipe_->takes(event)) return true;
    if (event->isPointerEvent() && (!marked_.isEmpty() || settingsCard_)) unmark();
    if (event->isPointerEvent() && fullSlot_ && fullSlot_->isVisible() && !layout_.paneOver())
        for (const auto& point : static_cast<QPointerEvent*>(event)->points())
            if (within(fullSlot_, point.position())) {
                use();
                break;
            }
    return false;
}

void PresentationHost::persona(bool visible, const QString& origin) {
    submit({0, origin.toStdString(), exp::IntentKind::Persona, {}, visible, 0});
}

// ---- Decisions. The newest presentation decision replaces an older one being
// executed (L8 has fenced it); execution waits for the event loop.

void PresentationHost::onDecision(const exp::Decision& decision) {
    // Install first. A direct observer may submit another decision from decided().
    if (decision.status == exp::DecisionStatus::Pending && current(decision)) {
        if (decision.kind == exp::IntentKind::Persona) persona_ = decision;
        else presenting_ = decision;
        schedule();
    }
    // What is up already was asked for again, by the person or by Nina's tool for them: the left window makes room for it too.
    // (The record says "denied" to the person's: nothing is to be done there.)
    if (decision.kind == exp::IntentKind::Select)
        for (const auto& card : projection_.stack)
            if (card.up && card.presentation == decision.target) emit viewAgain();
    emit decided(decision);
}

bool PresentationHost::current(const exp::Decision& d) const {
    const auto p = experience_->projection();
    const auto pending = d.kind == exp::IntentKind::Persona ? p.pendingPersona : p.pending;
    return p.epoch == d.epoch && pending == d.decision;
}

bool PresentationHost::live(const exp::Decision& d) const {
    if (!current(d)) return false;
    if (d.kind != exp::IntentKind::Select) return true;
    const auto id = QString::fromStdString(d.feature);
    const auto state = registry_.state(id);
    return registry_.generation(id) == d.generation && state != State::Stopping &&
           state != State::Disabled && state != State::Failed && state != State::Missing;
}

void PresentationHost::schedule() {
    if (executing_) {
        again_ = true;
        return;
    }
    if (queued_) return;
    queued_ = true;
    QTimer::singleShot(0, this, &PresentationHost::execute);
}

void PresentationHost::setPersona(PersonaComponent* component) {
    component_ = component;
    connect(component, &PersonaComponent::applied, this, &PresentationHost::personaPlaced);
    connect(component, &PersonaComponent::changed, this, &PresentationHost::personaPlaced);
    connect(component, &PersonaComponent::asked, this, [this](const QString& what) {
        if (what != "hear") touched();
        if (what == "home") home("persona");
        else if (what == "small") minimize();
        else if (what == "hear") emit turnedToHer();
        else settings({}, "persona");
    });
    connect(component, &PersonaComponent::stepped, this, [this](const QString& way) { touched(); step("nina", way); });
}

// The component answered a placement, or its state changed: settle a waiting
// persona decision.
void PresentationHost::personaPlaced() {
    if (!awaitingPersona_) return;
    const auto d = *awaitingPersona_;
    if (!current(d)) return awaitingPersona_.reset();  // superseded: the newer one settles
    if (component_ && component_->placement() == PersonaComponent::Placement::Pending) return;
    awaitingPersona_.reset();
    settlePersona(d);
    schedule();  // the layout has settled: it is reported
}

// One rule for the immediate and the delayed path. The component's latest
// placement (it follows the region, so the layout) decides; down, it cannot
// confirm and the layout alone is acknowledged (degraded: her region says so).
void PresentationHost::settlePersona(const exp::Decision& d) {
    using P = PersonaComponent::Placement;
    switch (component_ ? component_->placement() : P::Down) {
    case P::Pending:
        awaitingPersona_ = d;
        return;
    case P::Down:
        acknowledge(d, exp::Outcome::Applied);
        return;
    case P::Applied:
        if (component_->shown() == d.personaVisible) acknowledge(d, exp::Outcome::Applied);
        else acknowledge(d, exp::Outcome::Failed, component_->name() + " window did not follow the layout");
        return;
    case P::Failed: {
        // Her window is not where the layout puts it: undo the layout change, so
        // the shell, L8 and the screen agree again (L8 keeps the previous state).
        const auto reason = component_->name() + " window did not follow the layout: " + component_->error();
        qWarning("ivx-system-ui: Nina is not made %s: %s", d.personaVisible ? "large" : "small", qPrintable(reason));
        if (d.personaVisible) layout_.minimize();
        else layout_.restore();
        acknowledge(d, exp::Outcome::Failed, reason);
        return;
    }
    }
}

void PresentationHost::execute() {
    queued_ = false;
    executing_ = true;
    const bool may = !down_ || projection_.call;  // what is decided waits for the finger; Core goes on
    if (persona_ && may && layout_.measure().revision) {  // before the window has its size nothing of it can be confirmed
        const auto d = *persona_;
        if (current(d)) {
            if (d.personaVisible) layout_.restore();
            else layout_.minimize();
            layout_.measure();
            if (component_) component_->sync();
            awaitingPersona_.reset();
            settlePersona(d);
        }
        if (persona_ && persona_->decision == d.decision && persona_->epoch == d.epoch) persona_.reset();
    }
    if (presenting_ && may) {
        const auto d = *presenting_;
        bool done = true;
        if (current(d)) {
            if (d.mode == exp::Mode::Home) show(d, nullptr);
            else if (d.mode == exp::Mode::Settings) showSettings(d);
            else if (d.mode == exp::Mode::External)
                acknowledge(d, exp::Outcome::Failed, "external surfaces need the AGL compositor (UI-P07)");
            else done = present(d);
        }
        // Every call above can run QML or a direct observer. Preserve a replacement.
        if (done && presenting_ && presenting_->decision == d.decision && presenting_->epoch == d.epoch)
            presenting_.reset();
    }
    if (!leaving_.isEmpty() && !(presenting_ && presenting_->feature == leaving_.toStdString())) registry_.leavePane(std::exchange(leaving_, {}));
    refreshPane();
    refreshCards();
    cover();
    executing_ = false;
    if (std::exchange(again_, false)) schedule();
    else report();
}

// Read the actual slot and the descriptor for the hosted kind. No attachment
// (or a hidden/misplaced panel) cannot stand for a confirmed Home.
std::optional<std::string> PresentationHost::visiblePresentation() const {
    if (!homeSlot_ || !fullSlot_ || !settingsSlot_) return {};
    if (settingsSlot_->isVisible())
        return homeSlot_->isVisible() || fullSlot_->isVisible() ? std::nullopt : std::optional<std::string>("settings");
    if (homeSlot_->isVisible() && !fullSlot_->isVisible() && !homeSlot_->size().isEmpty())
        return std::string();
    if (homeSlot_->isVisible() || !fullItem_ || !(fullItem_->isVisible() || covered_) ||
        fullItem_->parentItem() != fullSlot_ || fullItem_->position() != QPointF() ||
        fullItem_->size().isEmpty() || fullItem_->size() != fullSlot_->size()) return {};
    const auto* app = features_.snapshot().find(shownFeature_);
    const auto* full = app ? app->first("full") : nullptr;
    if (!full || app->generation != registry_.generation(shownFeature_) ||
        registry_.state(shownFeature_) != State::Active) return {};
    return full->id.toStdString();
}

bool PresentationHost::acknowledge(const exp::Decision& d, exp::Outcome outcome, const QString& reason) {
    const auto layout = layout_.measure();
    const auto actual = visiblePresentation();
    if (!current(d)) return false;
    if (d.kind == exp::IntentKind::Select &&
        registry_.generation(QString::fromStdString(d.feature)) != d.generation) return false;
    const bool match = d.kind == exp::IntentKind::Persona ? layout.personaExpanded == d.personaVisible
                                                         : actual && *actual == d.target;
    if (outcome == exp::Outcome::Applied && (!layout.revision || !match || !live(d)))
        outcome = exp::Outcome::Failed;
    const auto failure = reason.isEmpty() && outcome == exp::Outcome::Failed
        ? QString("presentation or layout did not match") : reason;
    experience_->feedback({d.decision, d.epoch, d.generation, outcome, actual,
                          layout.personaExpanded, layout.revision, failure.toStdString()});
    return outcome == exp::Outcome::Applied;
}

bool PresentationHost::toTheEdge(const QString& feature) const {
    const auto* app = features_.snapshot().find(feature);
    const auto* full = app ? app->first("full") : nullptr;
    return full && full->edge;
}

// What is covered entirely is not drawn, and a film there is paused as anywhere else where nobody sees it. The slots stay as they are:
// they say what is up.
void PresentationHost::cover() {
    covered_ = layout_.paneOver();
    for (QQuickItem* each : {homeCards_.data(), settingsCards_.data(), fullItem_.data()})
        if (each) each->setVisible(!covered_);
}

void PresentationHost::front(const QQuickItem* slot) {
    if (slot == fullSlot_) fullSlot_->setProperty("edge", toTheEdge(shownFeature_));
    for (QQuickItem* each : {homeSlot_.data(), fullSlot_.data(), settingsSlot_.data()}) each->setVisible(each == slot);
    if (slot != settingsSlot_) {
        settings_.clear();
        settingsCard_ = control_ = nullptr;
        inside_ = false;
    }
    emit markedChanged();
}

// Core keeps one panel of a plugin: while this page is seen it is the plugin's settings, and its card
// again when Home is.
void PresentationHost::showSettings(const exp::Decision& d) {
    if (!homeSlot_ || !fullSlot_ || !settingsSlot_) {
        acknowledge(d, exp::Outcome::Failed, "missing shell slot");
        return;
    }
    if (fullItem_) fullItem_->setVisible(false);
    fullItem_ = nullptr;
    shownFeature_.clear();
    const bool there = settingsSlot_->isVisible();
    front(settingsSlot_);
    if (const auto* app = features_.snapshot().settings()) choose(app->id, app->opening(views_.value(app->id)));  // never a page without its place in the menu
    refreshSettings();
    if (!acknowledge(d, exp::Outcome::Applied)) {
        if (current(d) || !projection_.pending) home("system");  // what was there before is gone from its place
        return;
    }
    const auto section = settings_.value(QString::fromStdString(d.section));
    if (section && settingsCard_) {  // led there by the dial, which stands there now
        settingsCard_ = section;
        leaveMarked();
    }
    for (const auto& frame : settings_)
        if (auto* page = wholePage(frame)) {
            if (!d.section.empty()) QMetaObject::invokeMethod(page, "point", Q_ARG(QString, QString::fromStdString(d.section)));
            return;
        }
    if (section) QMetaObject::invokeMethod(settingsSlot_, "point", Q_ARG(QQuickItem*, section.data()));
    else if (!there) QMetaObject::invokeMethod(settingsSlot_, "toTop");
}

void PresentationHost::refreshSettings() {
    const auto before = configurable();
    settings_.removeIf([](auto it) { return !it.value(); });  // Core stopped it
    for (const auto& app : features_.snapshot().applications) {
        const auto state = registry_.state(app.id);
        if (app.generation != registry_.generation(app.id) || !registry_.isPlugin(app.id)) continue;
        if (state == State::Registered) registry_.initialize(app.id);
        if ((state != State::Ready && state != State::Active) || settings_.value(app.id)) continue;
        // The settings page has a place in it for each of the others (plugins/settings/web/plugins.js).
        if (std::any_of(settings_.begin(), settings_.end(), [](const auto& frame) { return wholePage(frame); })) continue;
        registry_.showView(app.id, views_.value(app.id));
        auto* item = registry_.present(app.id, "settings");
        if (!item) continue;  // it has none
        if (wholePage(item)) {
            for (const auto& other : std::exchange(settings_, {}))
                if (other) other->setParentItem(nullptr), other->setVisible(false);
        }
        cards_.remove(app.id);
        settings_[app.id] = item;
        item->setParentItem(settingsCards_);
        connect(item, &QQuickItem::implicitHeightChanged, this, &PresentationHost::arrange, Qt::QueuedConnection);
        if (auto* page = pageIn(item)) connect(page, SIGNAL(markChanged()), this, SIGNAL(markedChanged()));
    }
    arrange();
    if (configurable() != before) emit changed();
}

// Stage only the approved item. If attachment itself supersedes the decision,
// detach the candidate and keep the last confirmed surface until the next turn.
bool PresentationHost::show(const exp::Decision& d, QQuickItem* item) {
    if (!fullSlot_ || !homeSlot_ || !settingsSlot_) return acknowledge(d, exp::Outcome::Failed, "missing shell slot");
    const auto previous = fullItem_;
    const auto previousFeature = shownFeature_;
    const QPointer<QQuickItem> was = homeSlot_->isVisible() ? homeSlot_ : settingsSlot_->isVisible() ? settingsSlot_ : fullSlot_;
    QPointer<QQuickItem> candidate = item;
    if (candidate && candidate != previous) {
        cards_.remove(QString::fromStdString(d.feature));
        fullSlot_->setProperty("edge", toTheEdge(QString::fromStdString(d.feature)));
        place(candidate, fullSlot_);
    }
    if (live(d) && previous && previous != candidate) previous->setVisible(false);
    if (live(d)) {
        fullItem_ = candidate;
        shownFeature_ = QString::fromStdString(d.feature);
        front(d.mode == exp::Mode::Home ? homeSlot_ : fullSlot_);
        if (live(d) && acknowledge(d, exp::Outcome::Applied)) return true;
    }
    if (candidate && candidate != previous) {
        candidate->setVisible(false);
        if (candidate) candidate->setParentItem(nullptr);
    }
    fullItem_ = previous;
    shownFeature_ = previousFeature;
    if (previous) previous->setVisible(true);
    front(was);
    return false;
}

// False while Core is preparing the feature. Its registry notification resumes us.
bool PresentationHost::present(const exp::Decision& d) {
    const auto feature = QString::fromStdString(d.feature);
    if (!live(d)) return true;  // Core's next snapshot fences an invalidated selection.
    if (feature == paneFeature_) {
        acknowledge(d, exp::Outcome::Failed, feature + ": it has the left pane");
        return true;
    }
    switch (registry_.state(feature)) {
    case State::Starting:
        return false;
    case State::Registered: {
        bool started = false;
        if (registry_.isPlugin(feature)) {
            started = registry_.initialize(feature);
        } else {
            QStringList dependencies;
            auto model = binding_(registry_.manifest(feature), dependencies);
            if (!live(d)) return true;
            if (!model) {
                acknowledge(d, exp::Outcome::Failed, feature + ": no host binding");
                return true;
            }
            started = registry_.initialize(feature, dependencies, std::move(model));
        }
        if (!live(d)) return true;
        if (!started) acknowledge(d, exp::Outcome::Failed, feature + ": " + registry_.error(feature));
        return !started;
    }
    case State::Ready:
    case State::Active:
        break;
    default:
        return true;
    }
    QPointer<QQuickItem> item;
    if (shownFeature_ == feature && fullItem_) item = fullItem_;
    else if (fullSlot_) {
        registry_.give(feature, layout_.middle());
        registry_.showView(feature, views_.value(feature));
        item = registry_.present(feature, "full");
        if (item && item->metaObject()->indexOfProperty("closable") >= 0) {
            item->setProperty("closable", true);
            connect(item, SIGNAL(close()), this, SLOT(closeCard()), Qt::QueuedConnection);  // it may be deleted by this
        }
    }
    if (!live(d)) {
        // A newly created item has no visual parent yet. Leave it detached.
        // refreshCards() restores a replaced card when the feature is eligible.
        if (item && item != fullItem_) item->setVisible(false);
        return true;
    }
    if (!item || registry_.state(feature) != State::Active)
        acknowledge(d, exp::Outcome::Failed, feature + ": " + registry_.error(feature));
    else show(d, item);
    return true;
}

// ---- Core changes: feed L8's registry input, continue a waiting decision.

void PresentationHost::sync() {
    exp::RegistryInput input;
    input.revision = features_.snapshot().revision;
    for (const auto& app : features_.snapshot().applications) {
        exp::Feature f;
        f.id = app.id.toStdString();
        f.generation = app.generation;
        f.eligibility = (app.state == "Disabled" || app.state == "Stopping") ? exp::Eligibility::Disabled
                      : app.state == "Failed"   ? exp::Eligibility::Failed
                                                : exp::Eligibility::Eligible;
        f.readiness = app.state == "Starting" ? exp::Readiness::Starting
                    : (app.state == "Ready" || app.state == "Active") ? exp::Readiness::Ready
                                                                      : exp::Readiness::Idle;
        f.reason = app.error.toStdString();
        for (const auto& p : app.presentations) f.presentations.push_back({p.id.toStdString(), p.kind.toStdString()});
        input.features.push_back(std::move(f));
    }
    experience_->registry(input);
    for (const auto& f : input.features) experience_->active(f.id, registry_.goesOn(QString::fromStdString(f.id)));
    static_assert(int(CarState::Parked) == int(exp::Car::Parked) && int(CarState::Driving) == int(exp::Car::Driving));
    experience_->car(static_cast<exp::Car>(registry_.car()));
    if (!shownFeature_.isEmpty() && !fullItem_) shownFeature_.clear();  // Core stopped it
    schedule();
}

// Home content (shell-owned): each feature with a card presentation is started for it and stands
// in the column in descriptor order. A failed or disabled feature is not there and not restarted here.
// The card of what comes and goes (Visits.h) is there while that is. And one without a button in the bar waits for its plugin's
// first word, so that it does not come for a moment at the start.
bool PresentationHost::away(const ApplicationDescriptor& app) const {
    const auto visit = registry_.visit(app.id);
    return visit ? !visit->number : !app.launcher && registry_.isPlugin(app.id) && !registry_.seen(app.id);
}

void PresentationHost::refreshCards() {
    if (!homeCards_ || !settingsSlot_) return;
    if (settingsSlot_->isVisible()) return refreshSettings();
    const auto snapshot = features_.snapshot();
    for (const auto& app : snapshot.applications) {
        if (app.generation != registry_.generation(app.id) || !app.first("card") || app.id == shownFeature_ || (app.id == paneFeature_ && paneSize_ != PaneSize::Folded)) continue;
        if (presenting_ && presenting_->feature == app.id.toStdString()) continue;
        const auto state = registry_.state(app.id);
        if (state == State::Registered && registry_.isPlugin(app.id)) {
            registry_.initialize(app.id);
        } else if (state == State::Registered) {
            QStringList dependencies;
            auto model = binding_(registry_.manifest(app.id), dependencies);
            if (model && registry_.generation(app.id) == app.generation &&
                registry_.state(app.id) == State::Registered)
                registry_.initialize(app.id, dependencies, std::move(model));
        } else if (!away(app) && (state == State::Ready || (state == State::Active && !cards_.value(app.id)))) {
            if (auto* item = registry_.present(app.id, "card")) {
                if (registry_.generation(app.id) != app.generation ||
                    registry_.state(app.id) != State::Active ||
                    (presenting_ && presenting_->feature == app.id.toStdString())) continue;
                cards_[app.id] = item;
                item->setParentItem(homeCards_);
                connect(item, &QQuickItem::implicitHeightChanged, this, &PresentationHost::arrange, Qt::QueuedConnection);
                if (item->metaObject()->indexOfProperty("nothing") >= 0) connect(item, SIGNAL(nothingChanged()), this, SLOT(rearrange()), Qt::QueuedConnection);
                if (item->metaObject()->indexOfProperty("expandable") >= 0) {
                    item->setProperty("expandable", app.first("full") != nullptr);
                    connect(item, SIGNAL(expand()), this, SLOT(expandCard()), Qt::QueuedConnection);
                }
            }
        }
    }
    arrange();
}

// Where the borders stand once all that was decided is laid out.
exp::Stand PresentationHost::stand() const { return {paneItem_ ? int(held_ ? held_->size : paneSize_) : 0, experience_->projection().desiredPersona}; }

// What the left window's rules would take of a swipe: over the middle not in a call; and what returns by itself (navigation) no
// swipe takes off the screen.
exp::LeftCan PresentationHost::leftCan() const {
    const auto* app = features_.snapshot().find(paneFeature_);
    const auto* pane = app ? app->first("pane") : nullptr;
    const int left = stand().left;
    const auto* up = mode() == "full" && fullItem_ ? features_.snapshot().find(shownFeature_) : nullptr;
    const auto* its = up ? up->first("pane") : nullptr;
    const bool takes = !left && ruled() && its && its->full && !(pane && pane->returns);  // "not now" is no way to free it
    return {left == 1 && !projection_.call, left == 2 || (left == 1 && !(pane && pane->priority == 1)), takes};
}

QVariantMap PresentationHost::sizes() const {
    using W = exp::Window;
    const auto at = stand();
    const auto may = [&](W window, exp::Way way) { return borders_.would({window, way}, at, leftCan()) != exp::Borders::Move::None; };
    const auto of = [&](bool shown, W window) { return QVariantMap{{"shown", shown}, {"left", may(window, exp::Way::Left)}, {"right", may(window, exp::Way::Right)}}; };
    return {{"left", of(layout_.paneShown() && ruled(), W::Left)},
            {"middle", of(mode() == "full" && fullItem_ && !layout_.paneOver(), W::Middle)},
            {"nina", of(!layout_.personaExpanded(), W::Nina)}};
}

bool PresentationHost::step(const QString& window, const QString& way) {
    const auto w = exp::windowOf(window.toStdString());
    const auto to = exp::wayOf(way.toStdString());
    return w && to && step({*w, *to});
}

bool PresentationHost::step(exp::Step step) {
    using Move = exp::Borders::Move;
    const auto what = borders_.step(step, stand(), leftCan());
    if (what == Move::NinaSmall || what == Move::NinaOpen) wish(what == Move::NinaSmall && !borders_.pushed());  // by the left window: not their wish of her
    return move(what);
}

void PresentationHost::wish(bool small) {
    if (!kept_.isEmpty()) {
        const auto text = QJsonDocument(QJsonObject{{"nina", small ? "small" : "open"}}).toJson(QJsonDocument::Compact);
        QSaveFile file(kept_);
        if (!QDir().mkpath(QFileInfo(kept_).path()) || !file.open(QIODevice::WriteOnly) || file.write(text) != text.size() || !file.commit())
            qWarning("Nina's size is not kept: %s: %s", qPrintable(kept_), qPrintable(file.errorString()));
    }
}

void PresentationHost::restore() {
    emit turnedToHer();
    const bool stepped = step({exp::Window::Nina, exp::Way::Left});
    // Her sign is seen, so she is small, whatever the record says of her: a tap on it is never for nothing.
    const bool behind = !stepped && !layout_.personaExpanded();
    if (behind) {
        wish(false);
        persona(true, "orb");
    }
    // Said each time: with no line the tap never came here, and somebody else on the screen has it.
    qInfo("ivx-system-ui: Nina's sign: %s", stepped ? "she is opened" : behind ? "she is opened, though the record had her open" : "she is open already");
}

void PresentationHost::keep(const QString& file) {
    QFile was(file);
    const bool small = was.open(QIODevice::ReadOnly) && QJsonDocument::fromJson(was.readAll()).object()["nina"] == "small";
    if (small) minimize();
    kept_ = file;
}

bool PresentationHost::move(exp::Borders::Move move) {
    using Move = exp::Borders::Move;
    switch (move) {
    case Move::None: return false;
    case Move::LeftLarger:
        if (const auto* app = features_.snapshot().find(paneFeature_); app && app->first("pane") && app->first("pane")->full) toMiddle();
        else emit paneStep(1);
        break;
    case Move::LeftTakes: emit viewPut(shownFeature_); break;
    case Move::LeftSmaller: emit paneStep(-1); break;
    case Move::NinaSmall: persona(false, "persona"); break;
    case Move::NinaOpen: persona(true, "orb"); break;
    }
    emit sizesChanged();
    return true;
}

void PresentationHost::toMiddle() {
    const auto who = paneFeature_;
    emit paneClosed();
    emit viewOpened(who);
    open(who, views_.value(who));
}

void PresentationHost::setPane(const QString& feature, PaneSize size, bool now, bool under, const QString& middle, const QString& away) {
    held_ = {feature, size, under, !middle.isEmpty() ? middle : held_ && held_->middle != feature ? held_->middle : QString(), !away.isEmpty() ? away : held_ && middle.isEmpty() ? held_->away : QString()};
    if (now || !down_) layPane();
}

void PresentationHost::layPane() {
    if (!held_) return;
    const auto [feature, size, under, middle, away] = *std::exchange(held_, std::nullopt);
    if (feature != paneFeature_) {
        const bool goesOn = !middle.isEmpty() && middle == paneFeature_ && paneItem_;
        if (goesOn) leaving_ = paneFeature_, paneItem_ = nullptr;
        else registry_.leavePane(paneFeature_);
        paneFeature_ = feature;
        if (goesOn) open(leaving_);
        for (const auto& card : projection_.stack)
            if (card.feature == feature.toStdString()) {  // it goes from the middle to the pane, and is no open card any more
                close(QString::fromStdString(card.presentation), "system");
                break;
            }
        if (!middle.isEmpty() && !goesOn) open(middle);
        emit changed();
    } else if (!middle.isEmpty()) {
        open(middle);  // the car stands: its picture may be shown again
    }
    // Its picture may not be shown now: it goes on as its card on Home.
    const auto up = std::find_if(projection_.stack.begin(), projection_.stack.end(), [](const auto& card) { return card.up; });
    if (!away.isEmpty() && up != projection_.stack.end() && up->feature == away.toStdString()) home("system");
    paneSize_ = size;
    under_ = under;
    schedule();
}

void PresentationHost::refreshPane() {
    if (!pane_) return;
    if (!paneFeature_.isEmpty() && registry_.isPlugin(paneFeature_)) {
        const auto state = registry_.state(paneFeature_);
        if (state == State::Registered) registry_.initialize(paneFeature_);
        if (paneSize_ != PaneSize::Folded) registry_.give(paneFeature_, layout_.roomOf(paneSize_));
        if (!paneItem_ && paneSize_ != PaneSize::Folded && (state == State::Ready || state == State::Active) && (paneItem_ = registry_.present(paneFeature_, "pane"))) {
            place(paneItem_, pane_);
            // Each may be deleted by this.
            if (paneItem_ && paneItem_->metaObject()->indexOfSignal("close()") >= 0)
                connect(paneItem_, SIGNAL(close()), this, SIGNAL(paneClosed()), Qt::QueuedConnection);
            if (paneItem_ && paneItem_->metaObject()->indexOfSignal("fold()") >= 0)
                connect(paneItem_, SIGNAL(fold()), this, SIGNAL(paneHidden()), Qt::QueuedConnection);
            for (const char* sign : {"closable", "foldable"})
                if (paneItem_ && paneItem_->metaObject()->indexOfProperty(sign) >= 0) paneItem_->setProperty(sign, ruled());
            emit sizesChanged();  // another occupant, perhaps at the same size
        }
        if (paneItem_ && paneItem_->metaObject()->indexOfProperty("cornered") >= 0) paneItem_->setProperty("cornered", paneSize_ == PaneSize::Over);
        if (paneItem_) registry_.fold(paneFeature_, paneSize_ == PaneSize::Folded);  // before it is out of sight
        if (paneItem_ && paneSize_ != PaneSize::Folded && cards_.contains(paneFeature_)) {  // its card was on Home while it was
            cards_.remove(paneFeature_);
            registry_.leaveCard(paneFeature_);
        }
    }
    layout_.setPane(paneItem_ ? paneSize_ : PaneSize::Folded);
    cover();
    // A Nina that the pane had pushed small comes back with the space, and goes again.
    if (const std::tuple now(int(layout_.pane()), under_, paneFeature_); std::exchange(told_, now) != now) move(borders_.left(paneFeature_.toStdString(), stand(), under_));
    layout_.measure();
    if (fullItem_ && !shownFeature_.isEmpty() && shownFeature_ != paneFeature_) registry_.give(shownFeature_, layout_.middle());
}

// One line for the log when the layout has come to rest in another form, as it was measured. Who tests the car reads it.
void PresentationHost::report() {
    if (queued_ || held_ || presenting_ || persona_ || awaitingPersona_ || projection_.pending || projection_.pendingPersona) return;
    const auto at = layout_.measure();
    if (!at.revision) return;
    const auto rect = [](const QRect& r) { return QJsonArray{r.x(), r.y(), r.width(), r.height()}; };
    // What a view says of itself, by properties of its root item: `view`, and `starts`, how often it began its film anew. IVI Core's
    // frame is around that.
    const auto view = [this](QQuickItem* item, QJsonObject& out) {
        auto* content = item ? item->property("content").value<QQuickItem*>() : nullptr;
        if (!content) content = item;
        if (!content) return;
        if (const auto said = content->property("view").toString(); !said.isEmpty()) out["view"] = said;
        if (content->metaObject()->indexOfProperty("starts") < 0) return;
        if (const int starts = content->property("starts").toInt()) out["starts"] = starts;
        connect(content, SIGNAL(startsChanged()), this, SLOT(schedule()), Qt::UniqueConnection);
    };
    QJsonValue left, middle;
    if (layout_.paneShown()) {
        QJsonObject of{{"app", paneFeature_}, {"step", int(layout_.pane())}, {"rect", rect(at.pane)}};
        view(paneItem_, of);
        left = of;
    }
    if (!layout_.paneOver()) {
        QJsonObject of{{"app", mode() == "full" ? shownFeature_ : mode()}, {"rect", rect(at.application)}};
        if (mode() == "full") view(fullItem_, of);
        middle = of;
    }
    const QJsonObject nina{{"open", at.personaExpanded}, {"rect", at.personaExpanded ? QJsonValue(rect(at.persona)) : QJsonValue()}};
    QJsonObject all{{"left", left}, {"middle", middle}, {"nina", nina}};
    if (back_ > 0) all["back_s"] = back_;
    if (paneItem_ && !layout_.paneShown()) {
        const auto active = registry_.goesOn(paneFeature_);
        all["folded"] = QJsonObject{{"app", paneFeature_}, {"active", active ? QJsonValue(*active) : QJsonValue()}};
    }
    const auto line = QString::fromUtf8(QJsonDocument(all).toJson(QJsonDocument::Compact));
    if (std::exchange(reported_, line) == line) return;
    qInfo("ivx-system-ui: layout %s", qPrintable(line));
    emit reported(line);
}

// Hidden, Home keeps its places: the card that is up is away from it, and where the person was
// in the column must not move.
void PresentationHost::arrange() {
    if (!homeSlot_ || !settingsSlot_) return;
    const bool settings = settingsSlot_->isVisible();
    if (!settings && !homeSlot_->isVisible()) return;
    QQuickItem* page = settings ? settingsCards_ : homeCards_;
    if (settings) {
        QQuickItem* whole = nullptr;
        for (const auto& frame : settings_)
            if (wholePage(frame)) whole = frame;
        settingsSlot_->setProperty("whole", whole != nullptr);  // then from edge to edge
        if (whole) {
            page->setHeight(settingsSlot_->height());
            whole->setPosition({});
            whole->setSize(settingsSlot_->size());
            return;
        }
    }
    constexpr qreal Least = 80, Line = 55, Unsaid = 158;  // Live's 64 at the car's scale; a compact one; one that does not say its height
    constexpr qreal Lives = 0.75;  // the settings are Live's cards at 15 pixels a letter; the catalog is at 1.25 times Live's 16
    QList<QQuickItem*> items;
    QList<HomeCard> cards;
    const auto add = [&](const auto& app) {
        const auto* card = app.first("card");
        auto* item = (settings ? settings_ : cards_).value(app.id).data();
        if (!item || item->parentItem() != page) return;
        const bool visitor = !settings && registry_.visit(app.id);
        const bool out = (visitor && away(app)) || (!settings && item->property("nothing").toBool());  // Frame.qml: nothing to say
        if (!settings) item->setVisible(!out);
        if (out) return;
        items << item;
        const auto least = item->property("compact").toBool() ? Line : Least;
        if (settings && !item->property("page").toBool()) {  // a card of the catalog among Live's own, at their size
            item->setTransformOrigin(QQuickItem::TopLeft);
            item->setScale(Lives);
        }
        cards << HomeCard{item->implicitHeight() > 0 ? std::max(item->implicitHeight(), least) * item->scale() : Unsaid, !settings && card && !layout_.paneShown() && !visitor && homeHalf(app.id)};
    };
    // On the settings page: a plugin's own page of settings (Nina's), the shell's card, and what the others declare.
    auto apps = features_.snapshot().applications;
    if (!settings)
        std::stable_sort(apps.begin(), apps.end(), [this](const auto& a, const auto& b) {
            // What is there for a while stands first: it is the way back to it, and is seen without scrolling.
            const auto place = [this](const auto& app) { return registry_.visit(app.id) ? qsizetype(-1) : homePlace(app.id); };
            return std::pair(place(a), a.number) < std::pair(place(b), b.number);
        });
    if (settings)
        for (const auto& app : apps)
            if (app.first("settings")) add(app);
    if (settings)
        for (auto* own : page->childItems())
            if (!settings_.values().contains(own) && own->implicitHeight() > 0) {
                items << own;
                cards << HomeCard{own->implicitHeight()};
            }
    for (const auto& app : apps)
        if (!settings || !app.first("settings")) add(app);
    const auto places = homeColumn(cards, page->width(), 10);
    qreal bottom = 0;
    for (qsizetype i = 0; i < places.size(); ++i) {
        items[i]->setPosition(places[i].topLeft());
        items[i]->setSize(places[i].size() / items[i]->scale());
        bottom = std::max(bottom, places[i].bottom());
    }
    page->setHeight(bottom);
    if (!marked_.isEmpty() || settingsCard_) emit markedChanged();  // its card is another item after it was up
}

void PresentationHost::expandCard() {
    // Whose card it is the shell knows: one with a look of its own has no frame that could say it.
    QString id;
    for (auto card = cards_.cbegin(); card != cards_.cend(); ++card)
        if (card.value() == sender()) id = card.key();
    if (const auto* app = features_.snapshot().find(id))
        if (const auto* full = app->first("full")) select(full->id, "card");
}

void PresentationHost::closeCard() { close({}, "card"); }

void PresentationHost::place(QQuickItem* panel, QQuickItem* slot) {
    QPointer<QQuickItem> item = panel;
    const auto high = [slot] { return slot->height(); };
    item->setParentItem(slot);
    if (item) item->setPosition({0, 0});
    if (item) item->setSize({slot->width(), high()});
    if (item) item->setVisible(true);
    if (!item) return;
    connect(slot, &QQuickItem::widthChanged, item, [item, slot] {
        if (item && item->parentItem() == slot) item->setWidth(slot->width());
    });
    connect(slot, &QQuickItem::heightChanged, item, [item, slot, high] {
        if (item && item->parentItem() == slot) item->setHeight(high());
    });
}

}  // namespace ivx::ui
