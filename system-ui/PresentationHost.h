#pragma once

#include "../experience/Borders.h"
#include "../gesture/Swipe.h"
#include "Contracts.h"
#include "Dial.h"
#include "Experience.h"
#include "FeatureModel.h"
#include "LayoutManager.h"
#include "PersonaComponent.h"
#include "Registry.h"
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QTimer>
#include <QVariantList>
#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <tuple>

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
    Q_PROPERTY(bool pointer READ pointer CONSTANT FINAL)  // a bench with a mouse (IVX_POINTER=1): its pointer is seen
    // What a step of each window can do now: {left, middle, nina: {shown, left, right}}. The middle is the card that is open there.
    Q_PROPERTY(QVariantMap sizes READ sizes NOTIFY sizesChanged FINAL)
    Q_PROPERTY(bool textAllowed READ textAllowed NOTIFY changed FINAL)  // the car is known to be parked
    // Which of its views (IVX-HMI-BAR) each plugin's full page is told to show, by plugin: a view's id, or empty for its own page.
    Q_PROPERTY(QVariantMap views READ views NOTIFY changed FINAL)
    Q_PROPERTY(QString settingsOf READ settingsOf NOTIFY changed FINAL)  // whose page was opened from its settings, while it is up; empty: none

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
    // While a finger is down it waits for that, but `now`: a picture that may not be shown, or a call. `under`: something
    // holds it under the size that the person wants, and it will have it again.
    // `middle`: who had it until now and goes on in the middle, opened there without a break.
    void setPane(const QString& feature, PaneSize size, bool now = false, bool under = false, const QString& middle = {}, const QString& away = {});
    void open(const QString& feature, const QString& view = {});  // in the middle, whatever its manifest would like; at a node of its menu
    // From its settings to the node of its own menu that they are on (view.configure). While that page is up the bar's Settings, and the
    // page's own cross, lead back to this plugin's settings.
    void configure(const QString& feature, const QString& view);
    QString settingsOf() const { return settingsOf_; }
    bool pointer() const { return pointer_; }
    QVariantMap sizes() const;  // of each window: is it there, and what would a step left or right do now
    bool textAllowed() const { return projection_.text; }
    QVariantMap views() const;
    QString view(const QString& feature) const { return views_.value(feature); }
    const exp::Projection& projection() const { return projection_; }
    QQuickItem* card(const QString& feature) const { return cards_.value(feature); }
    QQuickItem* full() const { return fullItem_; }

    // Intents. Asynchronous: the decision is executed from the event loop.
    // Of a full presentation with views, `view` is the one its page shows; empty: its default_view, or its own page.
    Q_INVOKABLE void select(const QString& presentation, const QString& origin = "launcher", const QString& view = {});
    Q_INVOKABLE void home(const QString& origin = "launcher");
    // As a select, but `glyph` and `encoder` switch between open cards: whose card it is stays as it was.
    Q_INVOKABLE void next(const QString& origin = "encoder");
    Q_INVOKABLE void previous(const QString& origin = "encoder");
    Q_INVOKABLE void dock(const QString& origin = "encoder");
    Q_INVOKABLE void close(const QString& presentation = {}, const QString& origin = "card");  // empty: what is up
    Q_INVOKABLE void settings(const QString& feature = {}, const QString& origin = "gear");
    // A node of the settings' menu, as its button at the top bar opens it; the bar's Settings itself (`launcher`) opens the first.
    Q_INVOKABLE void settingsView(const QString& view, const QString& origin = "launcher");
    // The mark on Home, the dial's place among the cards that can be expanded. It stays while a card is up; a touch,
    // like the right dial pressed, takes it away. On the settings page it goes from card to card, and inside a card from
    // one control to the next: whatever has use() (the catalog's Button, Switch and Choice).
    QQuickItem* marked() const;
    QRectF markedAt() const;
    void mark(int by);
    void unmark();
    void expandMarked();  // or, on the settings page, into the marked card; inside it the control is used
    bool leaveMarked();   // out of the card on the settings page; false: it stands in none
    QString markedOf() const;  // whose card the mark stands at or in, on the page that is seen; empty: none
    QString dialsOf() const;   // whose page has both dials now; empty: none
    bool toPage(Dial event);  // a plugin's page that has the dials takes it; false: it is for nobody there
    void use();  // the card that is up was used, if one is
    // For a page that comes by itself (Visits.h): whose page is up once it has come to rest (`settings` too, empty: Home; none: it is on
    // its way); whether one may come now, which waits for a call, the settings, a finger and a page that says it `holds`; its claim to
    // L8, as Experience.h has it; its use, while what it shows lasts; and the way back from it, to `before` or Home.
    std::optional<QString> up() const;
    bool mayCome() const;
    void claim(const QString& feature, const QString& id, bool ended);
    void usedBy(const QString& feature) { experience_->use(feature.toStdString()); }
    bool isOpen(const QString& feature) const { return std::any_of(projection_.stack.begin(), projection_.stack.end(), [&](const auto& c) { return c.feature == feature.toStdString(); }); }
    void back(const QString& feature, const QString& before);
    // The person's hand was on the screen: a finger, a dial that moves something there, a step on Nina's window. What follows a
    // word of theirs by itself (ScreenByWord) gives way to a hand that came after the word.
    void touched() { hand_.start(); }
    bool touchedWithin(qint64 ms) const { return down_ || (hand_.isValid() && hand_.elapsed() < ms); }

    // The persona component, if any: persona decisions are acknowledged once its
    // window confirms the latest placement, failed (and the layout reverted) when
    // it reports another one, and on the layout alone (degraded) while it is down.
    void setPersona(PersonaComponent* component);
    // A replacement L8 (a new session): what was being executed for the old one is
    // dropped, the registry is fed again, and the shell returns to Home under the
    // new session (Home stops no activity and no audio).
    void rebind(exp::Experience& experience);

    // Where it is kept that the person made Nina small, over a start of the shell; as it says there she begins. Without it: open.
    void keep(const QString& file);

    void backAfter(double seconds) { back_ = seconds; }  // the pane's rules, for report()

    // One step of a border (IVX-HMI 20.11b): whatever asks for one asks here. False: nothing is to be done.
    bool step(exp::Step step);
    Q_INVOKABLE bool step(const QString& window, const QString& way);  // left | middle | nina, left | right
    Q_INVOKABLE void minimize() { step({exp::Window::Nina, exp::Way::Right}); }
    Q_INVOKABLE void restore();  // her sign was tapped

signals:
    void reported(const QString& layout);  // a new line of report()
    void turnedToHer();  // by the person's hand, on our own screen or in her window
    // What a person asks of the left pane; Experience is to answer it with setPane. A step of the border beside it, one size
    // larger or smaller; the cross in its frame, its sign to fold it away, and a finger that comes down on the middle while
    // somebody has the pane.
    void paneStep(int by);
    void paneClosed();
    void paneHidden();
    void paneTurned();
    // A plugin that has a presentation for the pane is opened, by its tab or its card. Said in place of a selection while
    // somebody is connected to it; else it opens in the middle.
    void paneAsked(const QString& feature);
    // A plugin that would like all that is free (its tip is `full`) is opened in the middle.
    void viewOpened(const QString& feature);
    void viewPut(const QString& feature);  // two fingers move it from the middle to the left window
    void paneUrgent(const QString& feature);  // it has something that cannot wait (navigation: a turn)
    void homeAgain();  // Home was asked for and is there already
    void viewAgain();  // what is up in the middle was asked for, by the person or by Nina's tool for them
    void changed();
    void sizesChanged();
    void markedChanged();
    void decided(const ivx::experience::Decision& decision);

protected:
    bool eventFilter(QObject* window, QEvent* event) override;  // a touch on the card that is up is its use

private slots:
    // The head that IVI Core draws around a plugin's card (ivi-core/catalog/Frame.qml).
    void expandCard();
    void rearrange() { arrange(); }
    void closeCard();
    void schedule();

private:
    void persona(bool visible, const QString& origin);
    void submit(exp::Intent intent);
    void onDecision(const exp::Decision& decision);
    void execute();
    bool current(const exp::Decision& decision) const;
    bool live(const exp::Decision& decision) const;
    std::optional<std::string> visiblePresentation() const;
    bool show(const exp::Decision& decision, QQuickItem* item);
    bool present(const exp::Decision& decision);
    bool acknowledge(const exp::Decision& decision, exp::Outcome outcome, const QString& reason = {});
    void sync();
    void refreshCards();
    bool away(const ApplicationDescriptor& app) const;  // its card has no place on Home now
    void refreshPane();
    void layPane();
    void fingers(QEvent* event);
    bool within(const QQuickItem* slot, QPointF point) const;
    bool ruled() const;  // somebody answers for the pane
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
    QString replaced_;  // it was up when its next version came: that one is opened where it was
    QString paneFeature_;
    PaneSize paneSize_ = PaneSize::Folded;
    struct Held {
        QString feature;
        PaneSize size;
        bool under;
        QString middle;
        QString away;
    };
    std::optional<Held> held_;  // the last answer, while a finger is down
    bool down_ = false;  // a finger: nothing moves under it but a picture that may not be shown, and a call
    QString leaving_;    // it goes from the pane to the middle: until it is there it is seen where it was
    QString reported_;   // the last line of the layout
    QElapsedTimer hand_;  // since the last touch
    double back_ = 0;    // after so many seconds the left window takes its width again; 0: there are no rules for it
    void report();
    bool covered_ = false;  // the left window is over the middle: what is there is hidden, and stays what it is
    void cover();
    bool toTheEdge(const QString& feature) const;
    const bool pointer_ = qEnvironmentVariable("IVX_POINTER") == "1";
    exp::Borders borders_;
    QString kept_;
    bool under_ = false;  // something holds the pane under the size that the person wants
    std::tuple<int, bool, QString> told_;  // the pane's size, under_ and whose it is, as the borders know them
    void wish(bool small);  // how the person wants Nina, kept over a start
    exp::Stand stand() const;
    exp::LeftCan leftCan() const;
    void toMiddle();  // what has the left window and opens with all that is free has that again
    bool move(exp::Borders::Move move);
    int windowAt(QPointF point) const;  // whose is a point: an exp::Window
    QList<QPointer<QQuickItem>> signs_;  // hers, while she is small
    std::unique_ptr<Swipe> swipe_;
    QPointer<QQuickItem> pane_, paneItem_;  // the shell's, and what is in it
    QPointer<QObject> window_;
    QHash<QString, QPointer<QQuickItem>> cards_;     // feature -> card item
    QHash<QString, QPointer<QQuickItem>> settings_;  // plugin -> its settings, while their page is seen
    QString settingsOf_;             // see configure()
    QHash<QString, QString> views_;  // plugin -> the view its full page is told to show
    void choose(const QString& feature, const QString& view);
};

}  // namespace ivx::ui
