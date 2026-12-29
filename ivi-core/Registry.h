#pragma once

#include "Plugin.h"
#include "PluginNodes.h"
#include "Screen.h"
#include "SnapshotModel.h"
#include "WebPages.h"
#include <QJsonObject>
#include <QStringList>
#include <functional>
#include <map>
#include <memory>
#include <optional>

class QQuickItem;

namespace ivx {

// One registry on the host's Qt thread. The shell owns presentation policy.
// Two kinds of entry share its states, generations and notifications:
// - a fixture feature: a generated package whose backend is Core's child process;
// - a plugin (IVX-HMI §19): an installed plugin.yaml whose module runs in a plugin
//   host the platform owns. Core connects to it and never starts or stops it.
class Registry : public QObject {
    Q_OBJECT
public:
    enum class State { Missing, Registered, Disabled, Starting, Ready, Active, Stopping, Failed };

    Registry();
    ~Registry() override;

    // Explicit paths from the trusted SITL build. Discovery reads metadata only.
    bool discover(const QString& app, const QString& backend, const QJsonObject& expected);
    // What this device offers, asked at each plugin's discovery and activation.
    using PlatformSource = std::function<Platform()>;
    // For the plugins that are nodes, before they are discovered. Without it they are refused.
    void useNodes(std::unique_ptr<PluginNodes> nodes);
    // For the plugins whose panels are pages. Without it, what offers no WebView refuses them.
    void useWeb(std::unique_ptr<WebPages> web) { web_ = std::move(web); }
    // Read <root>/*/plugin.yaml in name order. A plugin with a view is a node: without useNodes() it is refused.
    struct Found {
        QString name;
        PluginRead::Outcome outcome;
        QString reason;
    };
    QList<Found> discoverPlugins(const QStringList& roots, PlatformSource platform);
    // One plugin while the car runs (ivx-docs, IVX-HMI-LIVE): it is installed (add), another version of it lies there now (replace),
    // or it goes (takeOut), and nothing else is made anew. `done` is called once, later, on this thread: with nothing when the plugin
    // can be shown, or is gone; else with the reason. One that is refused is as discoverPlugins would have left it.
    using Changed = std::function<void(const QString& why)>;
    // One that a person switched off (Platform::off) is in the list and nothing else. replace makes it so, or shows it again: it reads
    // what lies there now, and whether that is off.
    void add(const QString& name, Changed done);
    void replace(const QString& name, Changed done);
    void takeOut(const QString& name, Changed done);
    bool isPlugin(const QString& id) const;
    QStringList ids() const;
    State state(const QString& id) const;
    QString error(const QString& id) const;
    bool available(const QString& id) const;
    qint64 backendPid(const QString& id) const;
    // Environment variables (by prefix) no feature backend may inherit, e.g. a
    // persona component's credentials. Applied at each backend start.
    void withholdEnvironment(const QStringList& prefixes) { withheld_ = prefixes; }

    // Success admits an asynchronous start. Wait for Ready before activation.
    bool initialize(const QString& id, const QStringList& dependencies,
                    std::unique_ptr<SnapshotModel> model);
    // A plugin brings its own model. Ready means that its view can be shown; whether
    // its host answers is available().
    bool initialize(const QString& id);
    QQuickItem* activate(const QString& id);  // Borrowed until Active ends.
    // From Ready or Active: create the feature's "full" (Panel.qml) or "card" (Card.qml)
    // item, replacing the one shown before. Borrowed until the next present or Active ends.
    QQuickItem* present(const QString& id, const QString& kind);
    // "pane" (Pane.qml), for the left pane, is beside these: it takes the plugin's card or full item away, and stays when
    // its settings are presented, until leavePane.
    void leavePane(const QString& id);
    void leaveCard(const QString& id);  // what it has beside its pane, which is seen again
    void fold(const QString& id, bool folded);  // what its view is told of its pane
    // How much of the screen its expanded view has (HostModel::room). A plugin with two faces (Simple.qml, Full.qml) is shown
    // by the one for it: in a third the simple one. Its frame stays.
    void give(const QString& id, const QString& room);
    void showView(const QString& id, const QString& view);  // which of its views its full page shows (HostModel::view)
    // Day or night, "day" or "night", for every plugin: its model (HostModel::mode, a page's ivx.mode) and the catalog's Look in
    // its engine. The shell's word; IVI Core decides nothing of it.
    void setMode(const QString& mode);
    QString mode() const { return mode_; }
    QJsonObject manifest(const QString& id) const;  // Checked metadata, including optional UI.
    // Feature generation: new at discovery and at each failure. A change
    // invalidates sessions and decisions made against the old generation.
    quint64 generation(const QString& id) const;
    bool deactivate(const QString& id);
    bool setEnabled(const QString& id, bool enabled);
    bool remove(const QString& id);  // Only after teardown completes.

    // Whether the car stands, from Theia's State Management; Unknown without a node of Core's.
    CarState car() const { return car_; }
    // Whether text may be typed in the panels, from who decides it (Experience); not until it is said.
    void allowTyping(bool yes);

    // A plugin's process, from Theia's supervisor. Null: the supervisor does not have it, or has not said.
    const PluginProcess* process(const QString& id) const;
    // Something of the plugin goes on (it plays, waits); none: not known.
    std::optional<bool> goesOn(const QString& id) const;
    // What the plugin's view says in its state map of what comes and goes (README.md, "A page that comes by itself"): the number
    // of the visit that lasts, 0 while nobody is there or it was given up, none for a plugin that does not say it. `start` is of
    // the process whose number it is.
    struct Visit { quint64 number = 0; QString start; };
    std::optional<Visit> visit(const QString& id) const;
    bool holds(const QString& id) const;   // `holds`: its page is not covered by what comes by itself (a call)
    bool seen(const QString& id) const;    // its state has been read, or it is known not to come
    // Why Nina does not take this plugin, in her words, as its process has it from her; empty: she does, or is not there.
    QString ninaRefuses(const QString& id) const;
    // The on-screen keyboard's voice key, for Nina's core (PluginNodes.h).
    void hear(Hearing wanted) { if (nodes_) nodes_->hear(wanted); }
    void restart(const QString& id);  // asks the supervisor to start it again

    // Nina's word for the screen (plugins/screen), where it is installed: the shell's to answer, on this thread.
    std::function<void(const Screen::Wish&, Screen::Answer)> screenAsked;
    void tellScreen(const Screen& now);

    // The plugins as the Plugins card has them, by their names.
    std::vector<CarPlugin> carPlugins() const;
    // WebPages::Pictures: a plugin's small picture, of its folder, else of the marketplace; with `face`, the person's of that plugin.
    // `persona-nina` is Nina herself: her own neutral frame as she wears `face`, one of her looks (nina-qt/assets/personas), from `herFaces`.
    QByteArray picture(const QString& plugin, const QString& face = {}) const;
    QString titled(const QString& plugin) const;  // WebPages::Titles: its name for a person, its view's title, else what the marketplace has
    QString herFaces;  // the folder of her looks; empty: none
    bool settingsOf(const QVariantMap& given, std::function<void(bool came, const QVariantMap& reply)> answer);  // WebPages::Other

signals:
    // Queued, coalesced invalidation for membership, lifecycle and model
    // changes. Re-read ids(), state() and available() on delivery.
    void changed();
    // Of replace: before the plugin goes, and when its new version can be shown and changed() has said so.
    void leaving(const QString& id);
    void back(const QString& id);
    void carChanged();
    void dialed(ivx::Dial move);
    void dictated(const QString& text, bool final);
    void dictation(bool on, const QString& why);
    void configure(const QString& id);  // asked on the Plugins card: to the plugin's card of settings
    void configureAt(const QString& id, const QString& view);  // asked in its settings: to the node of its own menu that they are on (view.configure)
    void viewAsked(const QString& id, const QString& view);  // a page asks for a node of its menu (HostModel::askView)

private:
    void notify();
    bool notificationPending_ = false;
    void attached(uint32_t id, const QString& start, const QString& nina);
    std::unique_ptr<PluginNodes> nodes_;  // outlives the views in the entries
    std::unique_ptr<WebPages> web_;       // and so does this
    std::map<uint32_t, QString> starts_;  // the plugins that attached, by id
    std::map<uint32_t, QString> refused_;  // those that Nina does not take, with her words
    struct Entry;
    Entry* find(const QString& id) const;
    bool inner(const Entry& entry) const;
    Found admit(const QString& path, const QString& name, const Platform& offered);  // reads one plugin, and takes it
    void readAgain(const QString& name, Changed done);
    bool lasting(const QString& name) const;                   // its view.restart: it is neither exchanged nor let go while this runs
    void stays(const QString& name, const Changed& done);
    void whenReleased(Entry& entry, std::function<void()> then);
    void reach();
    QStringList roots_;
    struct Refused { CarPlugin plugin; };
    std::map<QString, Refused> turnedAway_;  // read and refused, by the folder's name
    std::map<QString, PluginManifest> persons_;  // `kind: persona`: Nina reads them; here they are in the car's list, and nothing else
    std::map<QString, PluginManifest> off_;  // switched off by a person (Platform::off): installed, listed, and nothing else
    std::map<QString, std::unique_ptr<Entry>> entries_;
    quint64 generations_ = 0;
    QStringList withheld_;
    PlatformSource platform_;
    CarState car_ = CarState::Unknown;
    bool typing_ = false;
    QString mode_ = "night";
    Screen screen_;
    std::vector<PluginManifest> own_;  // those whose node is in this process, without a view
    std::map<uint32_t, PluginProcess> processes_;
    QString halted(uint32_t id) const;  // for NodeModel's link

private slots:
    void restartPressed();
};

}  // namespace ivx
