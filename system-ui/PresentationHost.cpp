#include "PresentationHost.h"
#include <QJsonObject>
#include <QTimer>

namespace ivx::ui {

using State = Registry::State;

PresentationHost::PresentationHost(Registry& registry, FeatureModel& features, LayoutManager& layout,
                                   exp::Experience& experience, Binding binding)
    : registry_(registry), features_(features), layout_(layout), experience_(experience),
      binding_(std::move(binding)) {
    experience_.connect([this](const exp::Decision& d) { onDecision(d); },
                        [this](const exp::Projection& p) { projection_ = p; emit changed(); });
    // After the model (connected to Core first), so the snapshot is current here.
    connect(&features_, &FeatureModel::revisionChanged, this, &PresentationHost::sync);
    sync();
}

void PresentationHost::attach(QQuickItem* root) {
    fullSlot_ = find(root, "fullSlot");
    walk(root, [this](QQuickItem* item) {
        const auto parts = item->objectName().split('.');
        if (parts.size() == 3 && parts[0] == "slot") {
            auto& list = regions_[parts[1]];
            const int n = parts[2].toInt();
            while (list.size() <= n) list.append(nullptr);
            list[n] = item;
        }
    });
    refreshCards();
}

// ---- Intents.

void PresentationHost::submit(exp::Intent intent) {
    intent.request = ++requests_;
    intent.epoch = projection_.epoch;
    experience_.submit(intent);
}

void PresentationHost::select(const QString& presentation, const QString& origin) {
    submit({0, origin.toStdString(), exp::IntentKind::Select, presentation.toStdString(), true, 0});
}

void PresentationHost::home(const QString& origin) {
    submit({0, origin.toStdString(), exp::IntentKind::Home, {}, true, 0});
}

void PresentationHost::persona(bool visible, const QString& origin) {
    submit({0, origin.toStdString(), exp::IntentKind::Persona, {}, visible, 0});
}

// ---- Decisions. The newest presentation decision replaces an older one being
// executed (L8 has fenced it); execution waits for the event loop.

void PresentationHost::onDecision(const exp::Decision& decision) {
    emit decided(decision);
    if (decision.status == exp::DecisionStatus::Denied) return;
    if (decision.kind == exp::IntentKind::Persona) persona_ = decision;
    else presenting_ = decision;
    QTimer::singleShot(0, this, &PresentationHost::execute);
}

void PresentationHost::acknowledge(const exp::Decision& d, exp::Outcome outcome, const QString& reason) {
    const auto shown = outcome == exp::Outcome::Applied ? d.target : std::string();
    experience_.feedback({d.decision, d.epoch, d.generation, outcome, shown,
                          layout_.personaExpanded(), layout_.descriptor().revision, reason.toStdString()});
}

void PresentationHost::execute() {
    if (persona_) {
        const auto d = *persona_;
        persona_.reset();
        if (d.personaVisible) layout_.restore();
        else layout_.minimize();  // Nina keeps running; capture is not touched
        acknowledge(d, exp::Outcome::Applied);
    }
    if (!presenting_) return;
    const auto d = *presenting_;
    // Only the current decision is executed; a fenced one is dropped unapplied.
    if (!projection_.pending || *projection_.pending != d.decision) {
        presenting_.reset();
        return;
    }
    if (d.mode == exp::Mode::Home) {
        presenting_.reset();
        if (fullItem_) fullItem_->setVisible(false);  // the feature keeps running
        fullItem_.clear();
        shownFeature_.clear();
        acknowledge(d, exp::Outcome::Applied);
        refreshCards();
        return;
    }
    if (d.mode == exp::Mode::External) {
        presenting_.reset();
        acknowledge(d, exp::Outcome::Failed, "external surfaces need the AGL compositor (UI-P07)");
        return;
    }
    if (present(d)) presenting_.reset();
}

// Ensure readiness through Core, then attach. False while the feature starts.
bool PresentationHost::present(const exp::Decision& d) {
    const auto feature = QString::fromStdString(d.feature);
    if (registry_.generation(feature) != d.generation) {
        acknowledge(d, exp::Outcome::Failed, feature + " changed generation");
        return true;
    }
    switch (registry_.state(feature)) {
    case State::Starting:
    case State::Stopping:
        return false;  // sync() continues
    case State::Registered: {
        QStringList dependencies;
        auto model = binding_(registry_.manifest(feature), dependencies);
        if (!model) {
            acknowledge(d, exp::Outcome::Failed, feature + ": no host binding");
            return true;
        }
        if (!registry_.initialize(feature, dependencies, std::move(model))) {
            acknowledge(d, exp::Outcome::Failed, feature + ": " + registry_.error(feature));
            return true;
        }
        return false;
    }
    case State::Ready:
    case State::Active:
        break;
    default:
        acknowledge(d, exp::Outcome::Failed, feature + " is unavailable");
        return true;
    }
    auto* item = fullSlot_ ? registry_.present(feature, "full") : nullptr;
    if (!item) {
        acknowledge(d, exp::Outcome::Failed, feature + ": " + registry_.error(feature));
        return true;
    }
    if (fullItem_ && shownFeature_ != feature) fullItem_->setVisible(false);
    cards_.remove(feature);
    shownFeature_ = feature;
    fullItem_ = item;
    place(item, fullSlot_);
    acknowledge(d, exp::Outcome::Applied);
    refreshCards();  // the previous feature, if it has a card, returns to it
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
        f.eligibility = app.state == "Disabled" ? exp::Eligibility::Disabled
                      : app.state == "Failed"   ? exp::Eligibility::Failed
                                                : exp::Eligibility::Eligible;
        f.readiness = app.state == "Starting" ? exp::Readiness::Starting
                    : (app.state == "Ready" || app.state == "Active") ? exp::Readiness::Ready
                                                                      : exp::Readiness::Idle;
        f.reason = app.error.toStdString();
        for (const auto& p : app.presentations) f.presentations.push_back({p.id.toStdString(), p.kind.toStdString()});
        input.features.push_back(std::move(f));
    }
    experience_.registry(input);
    if (!shownFeature_.isEmpty() && !fullItem_) shownFeature_.clear();  // Core stopped it
    if (presenting_) QTimer::singleShot(0, this, &PresentationHost::execute);
    refreshCards();
}

// Home content (shell-owned): each feature with a card presentation gets the
// next slot of its region, in descriptor order, and is started for it. A failed
// or disabled feature leaves its slot empty and is not restarted here.
void PresentationHost::refreshCards() {
    QHash<QString, int> used;
    for (const auto& app : features_.snapshot().applications) {
        const auto* card = app.first("card");
        if (!card) continue;
        auto& regionSlots = regions_[card->region];
        const int n = used[card->region]++;
        QQuickItem* slot = n < regionSlots.size() ? regionSlots[n].data() : nullptr;
        if (!slot || app.id == shownFeature_) continue;
        if (presenting_ && presenting_->feature == app.id.toStdString()) continue;
        const auto state = registry_.state(app.id);
        if (state == State::Registered) {
            QStringList dependencies;
            if (auto model = binding_(registry_.manifest(app.id), dependencies))
                registry_.initialize(app.id, dependencies, std::move(model));
        } else if (state == State::Ready || (state == State::Active && !cards_.value(app.id))) {
            if (auto* item = registry_.present(app.id, "card")) {
                cards_[app.id] = item;
                place(item, slot);
            }
        } else if (auto item = cards_.value(app.id); item && item->parentItem() != slot) {
            place(item, slot);
        }
    }
}

void PresentationHost::place(QQuickItem* item, QQuickItem* slot) {
    item->setParentItem(slot);
    item->setVisible(true);
    item->setPosition({0, 0});
    item->setSize(slot->size());
    connect(slot, &QQuickItem::widthChanged, item, [item, slot] { item->setWidth(slot->width()); });
    connect(slot, &QQuickItem::heightChanged, item, [item, slot] { item->setHeight(slot->height()); });
}

}  // namespace ivx::ui
