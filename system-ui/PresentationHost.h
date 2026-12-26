#pragma once

#include "Contracts.h"
#include "Dial.h"
#include "Experience.h"
#include "FeatureModel.h"
#include "LayoutManager.h"
#include "PersonaComponent.h"
#include "Registry.h"
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QTimer>
#include <QVariantList>
#include <functional>
#include <memory>
#include <optional>

namespace ivx::ui {

namespace exp = ivx::experience;

// L7's side of the experience boundary. Gestures become L8 intents; L8's
// decisions are executed here: Core is asked for readiness, the approved QML is
// attached into the shell's regions, the layout is set, and the actual result is
// acknowledged with the decision's identity. Nothing here chooses what to show.
class PresentationHost : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString mode READ mode NOTIFY changed FINAL)        // applied: home | full | settings | unavailable
    Q_PROPERTY(QString active READ active NOTIFY changed FINAL)    // applied presentation (confirmed)
    Q_PROPERTY(QString pending READ pending NOTIFY changed FINAL)  // decided, not yet applied
    Q_PROPERTY(QString status READ status NOTIFY changed FINAL)
    Q_PROPERTY(QString policy READ policy CONSTANT FINAL)
    // The open cards, the newest first: [{feature, presentation, nina, up}].
    Q_PROPERTY(QVariantList stack READ stack NOTIFY changed FINAL)
    Q_PROPERTY(QRectF markedAt READ markedAt NOTIFY markedChanged FINAL)  // where the right dial stands on the page that is seen; empty: nowhere
    Q_PROPERTY(QStringList configurable READ configurable NOTIFY changed FINAL)  // whose settings are on the settings page
    Q_PROPERTY(QString pane READ pane NOTIFY changed FINAL)  // who has the left pane, seen or folded away
    Q_PROPERTY(bool pointer READ pointer CONSTANT FINAL)  // a bench with a mouse (IVX_POINTER=1): the windows have arrows
    // What the arrows of a window can do now: {pane, card, nina: {shown, smaller, larger}}. The card is the one that is open in the middle.
    Q_PROPERTY(QVariantMap sizes READ sizes NOTIFY sizesChanged FINAL)
    Q_PROPERTY(bool textAllowed READ textAllowed NOTIFY changed FINAL)  // the car is known to be parked

public:
    // Supplies the host-side binding (dependencies, projection) of a fixture feature.
    // A plugin needs none: Core links it to its host.
    using Binding = std::function<std::unique_ptr<SnapshotModel>(const QJsonObject& manifest,
                                                                 QStringList& dependencies)>;

    PresentationHost(Registry& registry, FeatureModel& features, LayoutManager& layout,
                     exp::Experience& experience, Binding binding);

    void attach(QQuickItem* root);  // finds fullSlot, home, settings and their .cards

    QString mode() const {
        if (!projection_.appliedValid) return "unavailable";
        return projection_.applied.empty() ? "home" : projection_.applied == "settings" ? "settings" : "full";
    }
    QString active() const { return projection_.appliedValid ? QString::fromStdString(projection_.applied) : QString(); }
    QString pending() const { return QString::fromStdString(projection_.pendingTarget); }
    QString status() const { return QString::fromStdString(projection_.status); }
    QString policy() const { return QString::fromStdString(experience_->name()); }
    QVariantList stack() const;
    QStringList configurable() const { return settings_.keys(); }
    QString pane() const { return paneFeature_; }
    // Carries out what is decided of the left pane: whose it is (empty: nobody's), and its size.
    // Its plugin runs on when it is folded and when it leaves. One that is not there leaves no hole.
    // While a finger is down it waits for that, but `now`: a picture that may not be shown, or a call.
    void setPane(const QString& feature, PaneSize size, bool now = false);
    bool pointer() const { return pointer_; }
    QVariantMap sizes() const;
    // An arrow: one size larger (1) or smaller (-1). For the pane it is the step of two fingers, and past its largest Nina made
    // small, whom the way back brings again. The card in the middle has Nina's room alone to take and to give back.
    Q_INVOKABLE void resize(const QString& who, int by);
    bool textAllowed() const { return projection_.text; }
    const exp::Projection& projection() const { return projection_; }
    QQuickItem* card(const QString& feature) const { return cards_.value(feature); }
    QQuickItem* full() const { return fullItem_; }

    // Intents. Asynchronous: the decision is executed from the event loop.
    Q_INVOKABLE void select(const QString& presentation, const QString& origin = "launcher");
    Q_INVOKABLE void home(const QString& origin = "launcher");
    // As a select, but `glyph` and `encoder` switch between open cards: whose card it is stays as it was.
    Q_INVOKABLE void next(const QString& origin = "encoder");
    Q_INVOKABLE void previous(const QString& origin = "encoder");
    Q_INVOKABLE void dock(const QString& origin = "encoder");
    Q_INVOKABLE void close(const QString& presentation = {}, const QString& origin = "card");  // empty: what is up
    Q_INVOKABLE void settings(const QString& feature = {}, const QString& origin = "gear");
    // The mark on Home, the dial's place among the cards that can be expanded. It stays while a card is up; a touch,
    // like the right dial pressed, takes it away. On the settings page it goes from card to card, and inside a card from
    // one control to the next: whatever has use() (the catalog's Button, Switch and Choice).
    QQuickItem* marked() const;
    QRectF markedAt() const;
    void mark(int by);
    void unmark();
    void expandMarked();  // or, on the settings page, into the marked card; inside it the control is used
    bool leaveMarked();   // out of the card on the settings page; false: it stands in none
    bool toPage(Dial event);  // a plugin's page that has the dials takes it; false: it is for nobody there
    void use();  // the card that is up was used, if one is

    // The persona component, if any: persona decisions are acknowledged once its
    // window confirms the latest placement, failed (and the layout reverted) when
    // it reports another one, and on the layout alone (degraded) while it is down.
    void setPersona(PersonaComponent* component);
    // A replacement L8 (a new session): what was being executed for the old one is
    // dropped, the registry is fed again, and the shell returns to Home under the
    // new session (Home stops no activity and no audio).
    void rebind(exp::Experience& experience);

    Q_INVOKABLE void minimize() { persona(false, "persona"); }
    Q_INVOKABLE void restore() {  // her orb was tapped
        emit turnedToHer();
        persona(true, "orb");
    }

signals:
    void turnedToHer();  // by the person's hand, on our own screen or in her window
    // What a person asks of the left pane by touch; Experience is to answer it with setPane. Two fingers that go sideways on the
    // pane: one size smaller toward the screen's edge, one larger away from it, said when the last finger is lifted. And the
    // cross in its frame, its sign to fold it away, and a finger that comes down on the middle while somebody has the pane.
    void paneStep(int by);
    void paneClosed();
    void paneHidden();
    void paneTurned();
    // A plugin that has a presentation for the pane is opened, by its tab or its card. Said in place of a selection while
    // somebody is connected to it; else it opens in the middle.
    void paneAsked(const QString& feature);
    void changed();
    void sizesChanged();
    void markedChanged();
    void decided(const ivx::experience::Decision& decision);

protected:
    bool eventFilter(QObject* window, QEvent* event) override;  // a touch on the card that is up is its use

private slots:
    // The head that IVI Core draws around a plugin's card (ivi-core/catalog/Frame.qml).
    void expandCard();
    void closeCard();

private:
    void persona(bool visible, const QString& origin);
    void submit(exp::Intent intent);
    void onDecision(const exp::Decision& decision);
    void schedule();
    void execute();
    bool current(const exp::Decision& decision) const;
    bool live(const exp::Decision& decision) const;
    std::optional<std::string> visiblePresentation() const;
    bool show(const exp::Decision& decision, QQuickItem* item);
    bool present(const exp::Decision& decision);
    bool acknowledge(const exp::Decision& decision, exp::Outcome outcome, const QString& reason = {});
    void sync();
    void refreshCards();
    void refreshPane();
    void layPane();
    void fingers(QEvent* event);
    bool within(const QQuickItem* slot, QPointF point) const;
    bool ruled() const;  // somebody answers for the pane
    bool swiped(QTouchEvent* event);  // true: it is the swipe's, and nobody else's
    void place(QQuickItem* item, QQuickItem* slot);
    void showSettings(const exp::Decision& decision);
    void refreshSettings();
    void front(const QQuickItem* slot);  // it is seen, the other two are not
    void arrange();  // the cards of the page that is seen, each in its place
    void project(const exp::Projection& projection);

    Registry& registry_;
    FeatureModel& features_;
    LayoutManager& layout_;
    exp::Experience* experience_;
    Binding binding_;
    exp::Projection projection_;
    uint64_t requests_ = 0;
    QTimer clock_;  // L8's times
    std::optional<exp::Decision> presenting_, persona_;  // decisions being executed
    QPointer<PersonaComponent> component_;
    std::optional<exp::Decision> awaitingPersona_;  // waits for the component's placement
    void personaPlaced();
    void settlePersona(const exp::Decision& decision);
    bool executing_ = false, queued_ = false, again_ = false;
    QString marked_;
    QPointer<QQuickItem> settingsCard_, control_;  // the same on the settings page; a control: inside the card
    bool inside_ = false;
    QList<QQuickItem*> settingsStops() const;
    QQuickItem* dialled() const;  // the page that has the dials
    QString shownFeature_;  // feature whose full item is attached
    QPointer<QQuickItem> fullItem_, fullSlot_, homeSlot_, homeCards_, settingsSlot_, settingsCards_;
    QString paneFeature_;
    PaneSize paneSize_ = PaneSize::Folded;
    std::optional<std::pair<QString, PaneSize>> held_;  // the last answer, while a finger is down
    bool down_ = false, taken_ = false;  // a finger; the one that is told that it is gone
    const bool pointer_ = qEnvironmentVariable("IVX_POINTER") == "1";
    bool madeRoom_ = false;  // an arrow made Nina small: the one back brings her
    int swipe_ = 0;  // while the fingers of one are down: the step it is
    QPointer<QQuickItem> pane_, paneItem_;  // the shell's, and what is in it
    QPointer<QObject> window_;
    QHash<QString, QPointer<QQuickItem>> cards_;     // feature -> card item
    QHash<QString, QPointer<QQuickItem>> settings_;  // plugin -> its settings, while their page is seen
};

}  // namespace ivx::ui
