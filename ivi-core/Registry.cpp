#include "Registry.h"
#include "Feature.h"
#include "NodeModel.h"
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QPluginLoader>
#include <QProcess>
#include <QProcessEnvironment>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include "ProjectionSurface.h"
#include <QtQml/qqml.h>
#include <QRegularExpression>
#include <QTimer>
#include <QScopedValueRollback>
#include <algorithm>
#include <optional>

// The QML module IVX.Catalog (catalog/) in this static library. Outside of any namespace, says Qt.
static void catalog() {
    Q_INIT_RESOURCE(catalog);
    Q_INIT_RESOURCE(scenes);
    // The catalog's own native part, for catalog/Projection.qml; no plugin imports it (tests/catalog/lint.py)
    static const int native = qmlRegisterType<ivx::ProjectionSurface>("IVX.Catalog.Native", 1, 0, "ProjectionSurface");
    Q_UNUSED(native);
}

namespace ivx {

// The catalog's palette in a plugin's engine (catalog/Look.qml, its `mode`): each plugin has an engine and a Look of its own.
static void paint(QQmlEngine& engine, const QString& mode) {
    if (auto* look = engine.singletonInstance<QObject*>("IVX.Catalog", "Look")) look->setProperty("mode", mode);
}

struct Registry::Entry : QObject {
    Registry& owner;
    const QString id;
    const QJsonObject meta;
    const QJsonArray required;
    const std::optional<PluginManifest> plugin;
    QPluginLoader loader;  // a feature's; a plugin's view is its node's library (PluginNodes.h)
    QProcess backend;
    QTimer timeout;
    State state = State::Registered;
    quint64 generation = ++owner.generations_;
    State afterStop = State::Registered;
    bool releasePending = false;
    bool goes = false;             // it is being taken out, for good or for its next version: nobody starts it again
    std::function<void()> released;  // then
    Registry::Changed ready;       // who waits for it to be shown, or to fail
    bool creatingPanel = false;
    QString error;
    std::unique_ptr<HostModel> model;
    SnapshotModel* projection = nullptr;  // model, of a fixture feature
    NodeModel* node = nullptr;            // model, of a plugin that is a node
    std::unique_ptr<PluginNodes::View> view;
    std::unique_ptr<QQmlEngine> engine;
    std::unique_ptr<QQmlComponent> component;
    std::unique_ptr<QQmlComponent> card, pane;
    std::unique_ptr<QQmlComponent> simple;     // of a plugin with two faces; component is then its full one, in the middle and in the pane
    std::unique_ptr<QQuickItem> moving;        // the one page of a plugin whose page moves; the frame that has it does not own it
    std::unique_ptr<QQuickItem> panel, aside;  // aside: in the left pane

    // A page that no frame has is not seen.
    void park() {
        if (moving && !moving->parentItem()) moving->setVisible(false);
    }

    Entry(Registry& owner, const QString& app, const QString& executable, const QJsonObject& meta)
        : owner(owner), id(meta["id"].toString()), meta(meta), required(meta["requires"].toArray()) {
        loader.setLoadHints({});  // Qt's default keeps a library for good, and is not taken back once the file is named
        loader.setFileName(app);
        backend.setProgram(executable);
        backend.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        timeout.setSingleShot(true);
        connect(&timeout, &QTimer::timeout, this, [this] {
            if (state == State::Starting) fail("Backend readiness timeout");
            else if (state == State::Stopping) backend.kill();
        });
        connect(&backend, &QProcess::started, this, [this] {
            if (state == State::Starting) {
                const auto guard = model->dispatch();
                const auto frame = projection->binding();
                if (state == State::Starting) send(frame);
            } else backend.closeWriteChannel();
        });
        connect(&backend, &QProcess::readyReadStandardOutput, this, &Entry::readFrames);
        connect(&backend, &QProcess::errorOccurred, this, [this](QProcess::ProcessError reason) {
            if (reason == QProcess::Crashed) return;  // finished handles unexpected exit.
            if (state == State::Stopping) {
                if (reason == QProcess::FailedToStart) stopped();
            } else {
                fail(backend.errorString());
            }
        });
        connect(&backend, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
            if (state == State::Stopping) stopped();
            else fail(status == QProcess::CrashExit ? "Backend crashed"
                                                   : QString("Unexpected backend exit %1").arg(code));
        });
    }

    Entry(Registry& owner, const PluginManifest& plugin)
        : owner(owner), id(plugin.name), meta({{"id", plugin.name}, {"number", int(plugin.id)}, {"version", plugin.version}, {"ui", plugin.ui}}), plugin(plugin) {}

    ~Entry() override {
        backend.disconnect(this);
        timeout.stop();
        release();
        if (backend.state() != QProcess::NotRunning) {
            backend.kill();
            backend.waitForFinished();
        }
    }

    // Whichever root of its own is for the room it has.
    QQmlComponent* face() const { return simple && model->room() == "third" ? simple.get() : component.get(); }

    void transition(State next) {
        state = next;
        owner.notify();
        if (ready && (next == State::Ready || next == State::Active || next == State::Failed))
            QTimer::singleShot(0, &owner, [tell = std::exchange(ready, {}), why = next == State::Failed ? error : QString()] { tell(why); });
    }

    // First what is seen of it. What its QML deletes later is deleted when the event loop has run, so for a plugin that goes, the
    // engine and the library that has their code go after that (stop, drain).
    void clear() {
        aside.reset();
        panel.reset();
        moving.reset();
        if (engine) engine->collectGarbage();
    }

    void release() {
        clear();
        pane.reset();
        card.reset();
        component.reset();
        simple.reset();
        engine.reset();
        if (model) model->revoke();
        projection = nullptr;
        node = nullptr;
        view.reset();  // it writes to the model until here
        model.reset();
        if (loader.isLoaded()) loader.unload();
    }

    void stopped() {
        // A child can exit while the model is still dispatching a signal.
        if (releasePending) return;
        timeout.stop();
        if (backend.isOpen()) backend.readAllStandardOutput();
        if (!goes) return transition(afterStop);
        if (released) QTimer::singleShot(0, &owner, std::exchange(released, {}));  // it stays Stopping: the bar has it dimmed until then
    }

    void stop(State next) {
        if (state == State::Stopping) return;
        timeout.stop();
        afterStop = next;
        transition(State::Stopping);
        if (!model) return stopped();  // Preflight failed before acquiring resources.
        releasePending = true;
        model->retire([this] {
            QTimer::singleShot(0, this, [this] {
                if (!goes) return drain();
                clear();
                QTimer::singleShot(0, this, &Entry::drain);
            });
        });
    }

    void drain() {
        release();
        releasePending = false;
        if (backend.state() == QProcess::NotRunning) return stopped();
        // Revoke first. Ignore trailing replies, close stdin, then bound the drain.
        backend.closeWriteChannel();
        timeout.start(500);
    }

    bool fail(QString reason) {
        if (state == State::Stopping) return false;
        error = std::move(reason);
        generation = ++owner.generations_;
        stop(State::Failed);
        return false;
    }

    bool hasCard() const {
        for (const auto& p : meta["ui"].toObject()["presentations"].toArray())
            if (p.toObject()["kind"] == "card") return true;
        return false;
    }

    void send(const QByteArray& frame) {
        if (frame.isEmpty() || frame.size() > 510 || backend.bytesToWrite() > 65536 ||
            backend.write(frame + '\n') != frame.size() + 1)
            fail("Backend pipe write failed");
    }

    void begin(std::unique_ptr<HostModel> next) {
        model = std::move(next);
        model->allowTyping(owner.typing_);
        model->setMode(owner.mode_);
        connect(model.get(), &HostModel::changed, &owner, &Registry::notify);
        connect(model.get(), &HostModel::viewAsked, &owner, [this](const QString& view) { emit owner.viewAsked(id, view); });
        error.clear();
        transition(State::Starting);
    }

    void startNode() {
        const auto at = owner.starts_.find(plugin->id);
        auto next = std::make_unique<NodeModel>(at == owner.starts_.end() ? QString() : at->second);
        node = next.get();
        node->halted(owner.halted(plugin->id));
        begin(std::move(next));
        QTimer::singleShot(0, node, [this] {
            if (state != State::Starting) return;
            QString why;
            view = owner.nodes_->load(*plugin, node, &why);
            if (view) loadView();
            else fail(why);
        });
    }

    void start(std::unique_ptr<SnapshotModel> next) {
        projection = next.get();
        begin(std::move(next));
        projection->fixtureInput_ = [this](const QByteArray& frame) {
            if (state == State::Ready || state == State::Active) send(frame);
        };
        timeout.start(3000);
        auto environment = QProcessEnvironment::systemEnvironment();
        for (const auto& key : environment.keys())
            for (const auto& prefix : owner.withheld_)
                if (key.startsWith(prefix)) environment.remove(key);
        backend.setProcessEnvironment(environment);
        backend.start();
    }

    void readFrames() {
        while (backend.canReadLine()) {
            const auto line = backend.readLine(512);
            if (state == State::Stopping) continue;
            if (!line.endsWith('\n')) {
                fail("Oversize backend frame");
                return;
            }
            const auto frame = line.chopped(1);
            if (state == State::Starting) {
                if (frame != id.toUtf8() + "-backend " IVX_CONTRACT_HASH) {
                    fail("Incompatible backend");
                    return;
                }
                load();
            } else if (state == State::Ready || state == State::Active) {
                const auto guard = model->dispatch();
                if (!projection->receive(frame)) {
                    fail("Invalid backend reply");
                    return;
                }
            }
        }
        if (state != State::Stopping && backend.bytesAvailable() > 510) fail("Oversize backend frame");
    }

    // The view: code from the plugin's own directory, vouched for by who installed it.
    bool loadView() {
        const auto guard = model->dispatch();
        engine = std::make_unique<QQmlEngine>();
        paint(*engine, owner.mode_);
        if (!plugin->web.isEmpty() && !owner.web_) return fail("no web view here");
        const auto load = [&](std::unique_ptr<QQmlComponent>& made, const char* name) {
            made = std::make_unique<QQmlComponent>(engine.get());
            made->loadUrl(QUrl("qrc:" + viewFolder(*plugin) + "/" + name + ".qml"));
            return made->isReady() || fail(made->errorString());
        };
        const auto form = plugin->qml.isEmpty() ? ViewForm() : viewForm(":" + viewFolder(*plugin), plugin->qml);
        if (!form.problem.isEmpty()) return fail(form.problem);
        const bool faces = form.faces;
        if (faces && !(load(simple, "Simple") && load(component, "Full"))) return false;
        for (const auto& value : meta["ui"].toObject()["presentations"].toArray()) {
            if (value.toObject()["web"].toBool()) continue;  // present() asks for the page
            const auto kind = value.toObject()["kind"].toString();
            if (faces && kind != "card") continue;
            if (!load(kind == "full" ? component : kind == "pane" ? pane : card, kind == "full" ? "Panel" : kind == "pane" ? "Pane" : "Card")) return false;
        }
        if (state != State::Starting) return false;
        transition(State::Ready);
        return true;
    }

    bool load() {
        const auto guard = model->dispatch();
        timeout.stop();
        auto* plugin = qobject_cast<Feature*>(loader.instance());
        if (!plugin) return fail(loader.errorString());
        const QUrl url("qrc:/ivx/" + id + "/Panel.qml");
        if (plugin->panel() != url) return fail("Unexpected panel URL");
        engine = std::make_unique<QQmlEngine>();
        paint(*engine, owner.mode_);
        component = std::make_unique<QQmlComponent>(engine.get(), url);
        if (!component->isReady()) return fail(component->errorString());
        if (hasCard()) {
            card = std::make_unique<QQmlComponent>(engine.get(), QUrl("qrc:/ivx/" + id + "/Card.qml"));
            if (!card->isReady()) return fail(card->errorString());
        }
        if (state != State::Starting) return false;
        transition(State::Ready);
        return true;
    }
};

Registry::Registry() { catalog(); }
Registry::~Registry() = default;

void Registry::notify() {
    if (notificationPending_) return;
    notificationPending_ = true;
    QTimer::singleShot(0, this, [this] {
        notificationPending_ = false;
        if (nodes_) nodes_->plugins(carPlugins());
        emit changed();
    });
}

Registry::Entry* Registry::find(const QString& id) const {
    auto entry = entries_.find(id);
    return entry == entries_.end() ? nullptr : entry->second.get();
}

bool Registry::discover(const QString& app, const QString& backend, const QJsonObject& expected) {
    const QFileInfo file(app), executable(backend);
    const auto id = expected.value("id").toString();
    static const QRegularExpression validId("\\A[a-z][a-z0-9_]*\\z");
    if (!file.isAbsolute() || !file.isFile() || !validId.match(id).hasMatch() || find(id) ||
        !executable.isAbsolute() || !executable.isFile() || !executable.isExecutable() ||
        expected.value("hostApi") != 1 || expected.value("profile") != "sitl" ||
        expected.value("contractSha256") != IVX_CONTRACT_HASH ||
        expected.value("requires").toArray().isEmpty() ||
        expected.value("backend") != id + "-backend" || expected.value("app") != id + "-app")
        return false;

    auto entry = std::make_unique<Entry>(*this, file.canonicalFilePath(),
                                         executable.canonicalFilePath(), expected);
    const auto metadata = entry->loader.metaData();
    if (metadata.value("IID") != IVX_FEATURE_IID ||
        metadata.value("MetaData").toObject() != expected)
        return false;
    entries_.emplace(id, std::move(entry));
    notify();
    return true;
}

Registry::Found Registry::admit(const QString& path, const QString& name, const Platform& offered) {
        auto read = readPlugin(path);
        const auto& plugin = read.manifest;
        off_.erase(name);
        if (plugin.removable && !plugin.own && offered.off.contains(name)) {
            turnedAway_.erase(name);
            persons_.erase(name);
            (off_[name] = plugin).name = name;  // of a manifest that cannot be read, the folder's
            return {name, PluginRead::Skipped, "it is switched off"};
        }
        const auto refuse = [&](const QString& reason) {
            read.outcome = PluginRead::Refused;
            read.reason = reason;
        };
        const bool person = !plugin.persona.isEmpty() && read.outcome == PluginRead::Skipped;
        if (const auto missing = person ? unmet(plugin, offered) : QString(); !missing.isEmpty()) refuse(missing);
        if (read.outcome == PluginRead::Loaded) {
            // The module's name is its place in the process's resources: one owner each.
            const auto taken = [&](const auto& entry) { return entry.second->plugin && entry.second->plugin->qml == plugin.qml; };
            const auto same = [&](const auto& entry) { return plugin.id && entry.second->plugin && entry.second->plugin->id == plugin.id; };
            if (const auto missing = unmet(plugin, offered); !missing.isEmpty()) refuse(missing);
            else if (find(plugin.name)) refuse("another feature has this name");
            else if (!plugin.qml.isEmpty() && (std::any_of(entries_.begin(), entries_.end(), taken) ||
                     QFileInfo::exists(":/qt/qml/" + QString(plugin.qml).replace('.', '/') + "/qmldir")))
                refuse("view.qml " + plugin.qml + " is taken");
            else if (const auto other = std::find_if(entries_.begin(), entries_.end(), same); other != entries_.end())
                refuse(QString("id %1 is already %2's").arg(plugin.id).arg(other->first));
            else if (!nodes_) refuse("this build has no node of IVI Core's");
        }
        if (read.outcome == PluginRead::Loaded) {
            if (const auto problem = nodes_->problem(plugin); !problem.isEmpty()) refuse(problem);
            else entries_.emplace(plugin.name, std::make_unique<Entry>(*this, plugin)), nodes_->know(plugin);
        }
        if (plugin.own && nodes_ && read.outcome == PluginRead::Skipped) {
            nodes_->know(plugin);
            own_.push_back(plugin);
        }
        turnedAway_.erase(name);
        persons_.erase(name);
        if (person && read.outcome == PluginRead::Skipped) persons_[name] = plugin;
        if (read.outcome == PluginRead::Refused)
            turnedAway_[name] = {{name, plugin.version, plugin.category.isEmpty() ? QStringLiteral("skills") : plugin.category, plugin.about, "refused", read.reason, false, false, plugin.removable, plugin.avatar, plugin.ui["name"].toString()}};
        return {name, read.outcome, read.reason};
}

// The hosts that the plugins' pages may reach: all of them together, for there is one engine.
void Registry::reach() {
    if (!web_) return;
    QStringList hosts;
    for (const auto& entry : entries_)
        if (const auto& plugin = entry.second->plugin; plugin && !plugin->web.isEmpty()) hosts << plugin->hosts;
    hosts.removeDuplicates();
    web_->reach(hosts);
}

void Registry::add(const QString& name, Changed done) {
    if (find(name) || persons_.count(name)) return QTimer::singleShot(0, this, [done] { done("it is here already"); });
    readAgain(name, std::move(done));
}

void Registry::readAgain(const QString& name, Changed done) {
    const auto say = [&](const QString& why) { QTimer::singleShot(0, this, [done, why] { done(why); }); };
    const auto dirs = pluginDirs(roots_);
    const auto dir = std::find_if(dirs.begin(), dirs.end(), [&](const auto& d) { return d.name == name && !d.shadowed; });
    if (dir == dirs.end()) return notify(), say("there is no plugin of this name");
    if (std::any_of(own_.begin(), own_.end(), [&](const auto& m) { return m.name == name; })) return say("it is a part of IVI Core");
    const auto found = admit(dir->path, name, platform_());
    reach();
    notify();
    if (persons_.count(name) || off_.count(name)) return say({});  // nothing of it is shown or starts
    if (found.outcome != PluginRead::Loaded) return say(found.reason);
    find(name)->ready = std::move(done);
    initialize(name);
}

void Registry::whenReleased(Entry& entry, std::function<void()> then) {
    entry.goes = true;
    entry.released = std::move(then);
    if (entry.state == State::Stopping) return;  // it fails just now: `stopped` comes
    entry.stop(State::Registered);
}

bool Registry::lasting(const QString& name) const {
    const auto* entry = find(name);
    return entry && entry->plugin && entry->plugin->restart;
}

void Registry::stays(const QString& name, const Changed& done) {
    QTimer::singleShot(0, this, [done, why = name + " keeps a library in the System UI (view.restart): it changes when that starts again"] { done(why); });
}

void Registry::replace(const QString& name, Changed done) {
    auto* entry = find(name);
    if (!entry && (turnedAway_.count(name) || persons_.count(name) || off_.count(name))) return readAgain(name, std::move(done));  // the version before was refused, is files, or is off
    if (!entry || !entry->plugin || entry->goes)
        return QTimer::singleShot(0, this, [done, why = QString(entry && entry->goes ? "it is being changed already" : "there is no plugin of this name")] { done(why); });
    if (entry->plugin->restart) return stays(name, done);
    emit leaving(name);
    whenReleased(*entry, [this, name, done = std::move(done)] {
        // Within one turn of the event loop: who looks at the list sees the plugin in its place all the time.
        nodes_->forget(*find(name)->plugin);
        entries_.erase(name);
        readAgain(name, [this, name, done](const QString& why) {
            if (why.isEmpty()) emit back(name);
            done(why);
        });
    });
}

void Registry::takeOut(const QString& name, Changed done) {
    auto* entry = find(name);
    if (!entry && turnedAway_.erase(name) + persons_.erase(name) + off_.erase(name)) return notify(), QTimer::singleShot(0, this, [done] { done({}); });
    if (!entry || !entry->plugin || entry->goes)
        return QTimer::singleShot(0, this, [done, why = QString(entry && entry->goes ? "it is being changed already" : "there is no plugin of this name")] { done(why); });
    if (entry->plugin->restart) return stays(name, done);
    whenReleased(*entry, [this, name, done = std::move(done)] {
        // What its process said of itself is kept: it says it once, and may run on until the plugin is put back. Another one says it anew.
        nodes_->forget(*find(name)->plugin);
        entries_.erase(name);
        reach();
        notify();
        QTimer::singleShot(0, this, [done] { done({}); });
    });
}

QList<Registry::Found> Registry::discoverPlugins(const QStringList& roots, PlatformSource platform) {
    platform_ = std::move(platform);
    roots_ = roots;
    turnedAway_.clear();
    persons_.clear();
    off_.clear();
    const auto offered = platform_();
    QList<Found> found;
    for (const auto& dir : pluginDirs(roots))
        found.append(dir.shadowed ? Found{dir.name, PluginRead::Refused, Shadowed} : admit(dir.path, dir.name, offered));
    reach();
    // All of them are known when the first can attach.
    if (QString why; nodes_ && !nodes_->serve(&why)) qCritical("plugins' nodes: %s", qPrintable(why));
    notify();
    return found;
}

void Registry::setMode(const QString& mode) {
    if (std::exchange(mode_, mode) == mode) return;
    for (const auto& [name, entry] : entries_) {
        if (entry->engine) paint(*entry->engine, mode);
        if (entry->model) entry->model->setMode(mode);
    }
}

void Registry::allowTyping(bool yes) {
    if (std::exchange(typing_, yes) == yes) return;
    for (const auto& [name, entry] : entries_)
        if (entry->model) entry->model->allowTyping(yes);
}

void Registry::useNodes(std::unique_ptr<PluginNodes> nodes) {
    nodes_ = std::move(nodes);
    nodes_->attached = [this](uint32_t id, const QString& start, const QString& nina) {
        QMetaObject::invokeMethod(this, [this, id, start, nina] { attached(id, start, nina); }, Qt::QueuedConnection);
    };
    nodes_->car = [this](CarState now) {
        QMetaObject::invokeMethod(this, [this, now] { car_ = now; emit carChanged(); }, Qt::QueuedConnection);
    };
    nodes_->processes = [this](const std::map<uint32_t, PluginProcess>& now) {
        QMetaObject::invokeMethod(this, [this, now] {
            processes_ = now;
            for (const auto& [name, entry] : entries_)
                if (entry->node) entry->node->halted(halted(entry->plugin->id));
            notify();
        }, Qt::QueuedConnection);
    };
    nodes_->dictated = [this](const QString& text, bool final) {
        QMetaObject::invokeMethod(this, [this, text, final] { emit dictated(text, final); }, Qt::QueuedConnection);
    };
    nodes_->dictation = [this](bool on, const QString& why) {
        QMetaObject::invokeMethod(this, [this, on, why] { emit dictation(on, why); }, Qt::QueuedConnection);
    };
    nodes_->pluginAsked = [this](const QString& id, bool configured) {
        QMetaObject::invokeMethod(this, [this, id, configured] { configured ? emit configure(id) : restart(id); }, Qt::QueuedConnection);
    };
    nodes_->live = [this](const QString& what, const QString& name, std::function<void(const QString&, bool)> told) {
        QMetaObject::invokeMethod(this, [this, what, name, told = std::move(told)] {
            Changed done = [this, what, name, told](const QString& why) { told(why, !why.isEmpty() && what != "add" && lasting(name)); };
            if (what == "add") add(name, std::move(done));
            else if (what == "replace") replace(name, std::move(done));
            else if (what == "remove") takeOut(name, std::move(done));
            else done("no such change: " + what);
        }, Qt::QueuedConnection);
    };
    nodes_->asked = [this](const Screen::Wish& wish, Screen::Answer answer) {
        QMetaObject::invokeMethod(this, [this, wish, answer = std::move(answer)]() mutable {
            screenAsked ? screenAsked(wish, std::move(answer)) : answer(Screen::Outcome::NotSeen, {});
        }, Qt::QueuedConnection);
    };
    nodes_->screen(screen_);
}

void Registry::tellScreen(const Screen& now) {
    screen_ = now;
    if (nodes_) nodes_->screen(now);
}

void Registry::attached(uint32_t id, const QString& start, const QString& nina) {
    starts_[id] = start;
    if (std::exchange(refused_[id], nina) != nina) notify();
    for (const auto& [name, entry] : entries_)
        if (entry->node && entry->plugin->id == id) return entry->node->attached(start);
}

const PluginProcess* Registry::process(const QString& id) const {
    const auto* entry = find(id);
    const auto at = entry && entry->plugin && entry->plugin->id ? processes_.find(entry->plugin->id) : processes_.end();
    return at == processes_.end() ? nullptr : &at->second;
}

std::optional<bool> Registry::goesOn(const QString& id) const {
    const auto* entry = find(id);
    return entry && entry->node ? entry->node->goesOn() : std::nullopt;
}

std::optional<Registry::Visit> Registry::visit(const QString& id) const {
    const auto* entry = find(id);
    const auto said = entry && entry->node ? entry->node->state().value("visit") : QVariant();
    if (!said.isValid()) return std::nullopt;
    const bool ended = entry->node->link() == "stopped" || entry->node->link() == "failed";
    return Visit{ended ? 0 : said.toULongLong(), entry->node->start()};
}

bool Registry::holds(const QString& id) const {
    const auto* entry = find(id);
    return entry && entry->node && entry->node->available() && entry->node->state().value("holds").toBool();
}

bool Registry::seen(const QString& id) const {
    const auto* entry = find(id);
    return !entry || !entry->node || entry->node->link() != "connecting";
}

QString Registry::ninaRefuses(const QString& id) const {
    const auto* entry = find(id);
    const auto at = entry && entry->plugin ? refused_.find(entry->plugin->id) : refused_.end();
    return at == refused_.end() ? QString() : at->second;
}

std::vector<CarPlugin> Registry::carPlugins() const {
    std::vector<CarPlugin> all;
    const auto add = [&](const PluginManifest& m) -> CarPlugin& {
        // A plugin that names no branch of the card: it is under Services when it reaches outside, else under Skills.
        const auto category = !m.category.isEmpty() ? m.category : m.hosts.isEmpty() ? QStringLiteral("skills") : QStringLiteral("services");
        return all.emplace_back(CarPlugin{m.name, m.version, category, m.about, "ready", {}, false, false, m.removable, m.avatar, m.ui["name"].toString()});
    };
    for (const auto& m : own_) add(m);
    for (const auto& [name, m] : persons_) add(m);
    for (const auto& [name, refused] : turnedAway_) all.push_back(refused.plugin);
    for (const auto& [name, m] : off_) add(m).state = "off";
    for (const auto& [id, entry] : entries_) {
        if (!entry->plugin) continue;
        auto& p = add(*entry->plugin);
        const auto* now = process(id);
        p.process = now && (!entry->plugin->served || now->stopped);  // to restart Nina for one of her cards is not for this card
        const bool shown = entry->state == State::Ready || entry->state == State::Active;
        if (now && now->stopped) {
            p.state = "stopped";
            if (now->failures) p.why = (now->failures == 1 ? tr("It failed once") : tr("It failed %1 times").arg(now->failures)) + (now->overMemory ? tr(", the last time because it used more memory than it may.") : ".");
        } else if (entry->state == State::Failed) {
            p.state = "failed";
            p.why = error(id);
        } else if (entry->state == State::Disabled) {
            p.state = "off";
        } else if (!shown) {
            p.state = "starting";
        } else if (!available(id)) {
            p.state = "not answering";
        } else if (const auto why = ninaRefuses(id); !why.isEmpty()) {  // it works by touch all the same
            p.state = "Nina does not take it";
            p.why = why;
        }
        p.settings = shown && (!entry->plugin->settings.isEmpty() || entry->plugin->ui.contains("configure") || inner(*entry));  // Core draws the card of the first
        for (const auto& one : entry->plugin->ui["presentations"].toArray()) p.settings |= shown && one.toObject()["kind"] == "settings";
    }
    std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
    return all;
}

QString Registry::halted(uint32_t id) const {
    const auto at = processes_.find(id);
    return at == processes_.end() || !at->second.stopped ? QString() : at->second.failures ? "failed" : "stopped";
}

// A person pressed it in the head that Core draws.
void Registry::restartPressed() { restart(sender()->property("plugin").toString()); }

void Registry::restart(const QString& id) {
    if (process(id)) nodes_->restart(find(id)->plugin->id);
}

bool Registry::isPlugin(const QString& id) const {
    auto* entry = find(id);
    return entry && entry->plugin;
}

QStringList Registry::ids() const {
    QStringList ids;
    for (const auto& entry : entries_) ids.append(entry.first);
    return ids;
}

Registry::State Registry::state(const QString& id) const {
    auto* entry = find(id);
    return entry ? entry->state : State::Missing;
}

QString Registry::error(const QString& id) const {
    auto* entry = find(id);
    return entry ? entry->error : QString();
}

qint64 Registry::backendPid(const QString& id) const {
    auto* entry = find(id);
    return entry ? entry->backend.processId() : 0;
}

bool Registry::available(const QString& id) const {
    auto* entry = find(id);
    return entry && (entry->state == State::Ready || entry->state == State::Active) &&
           entry->model->available();
}

bool Registry::initialize(const QString& id, const QStringList& dependencies,
                          std::unique_ptr<SnapshotModel> model) {
    auto* entry = find(id);
    if (!entry || entry->plugin || (entry->state != State::Registered && entry->state != State::Failed))
        return false;
    for (const auto& dependency : entry->required) {
        if (dependency.toString().isEmpty() || !dependencies.contains(dependency.toString()))
            return entry->fail("Missing dependency " + dependency.toString());
    }
    if (!model) return entry->fail("Missing host model");
    entry->start(std::move(model));
    return true;
}

bool Registry::initialize(const QString& id) {
    auto* entry = find(id);
    if (!entry || !entry->plugin || entry->goes || (entry->state != State::Registered && entry->state != State::Failed))
        return false;
    if (const auto missing = unmet(*entry->plugin, platform_()); !missing.isEmpty()) return entry->fail(missing);
    entry->startNode();
    return true;
}

QQuickItem* Registry::activate(const QString& id) {
    auto* entry = find(id);
    if (!entry || entry->state != State::Ready) return nullptr;
    return present(id, "full");
}

QJsonObject Registry::manifest(const QString& id) const {
    auto* entry = find(id);
    return entry ? entry->meta : QJsonObject();
}

quint64 Registry::generation(const QString& id) const {
    auto* entry = find(id);
    return entry ? entry->generation : 0;
}

QByteArray Registry::picture(const QString& plugin, const QString& face) const {
    static const QRegularExpression folder("\\A[a-z][a-z0-9-]*\\z");
    QString path;
    if (face.isEmpty()) {
        for (const auto& one : carPlugins()) if (one.name == plugin) path = one.avatar;
        if (path.isEmpty()) return nodes_ ? nodes_->offered(plugin) : QByteArray();
    } else if (!folder.match(face).hasMatch()) {
        return {};
    } else if (plugin == "persona-nina") {  // she is no plugin, and no plugin's name may be hers here
        if (!herFaces.isEmpty()) path = herFaces + "/" + face + "/neutral.webp";
    } else if (const auto off = off_.find(plugin); persons_.count(plugin) || (off != off_.end() && !off->second.persona.isEmpty())) {
        for (const auto& dir : pluginDirs(roots_)) if (dir.name == plugin && !dir.shadowed) path = dir.path + "/" + face + "/neutral.webp";
    }
    QFile file(path);
    return !path.isEmpty() && !QFileInfo(path).isSymLink() && file.size() < 1 << 20 && file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QString Registry::titled(const QString& plugin) const {
    for (const auto& one : carPlugins()) if (one.name == plugin && !one.title.isEmpty()) return one.title;
    return nodes_ ? nodes_->titled(plugin) : QString();
}

// One without a button in the bar, whose page is its own and not one of its settings: they are where a person reads how it is.
bool Registry::inner(const Entry& entry) const {
    const auto& ui = entry.plugin->ui;
    if (ui["launcher"] != false || ui.contains("configure") || ui.contains("menu_of")) return false;
    for (const auto& one : ui["presentations"].toArray()) if (one.toObject()["kind"] == "full") return true;
    return false;
}

// What a person can set of a plugin: its model's settings with their words in `declared`, and in `panel` the node of its own menu that it
// says its settings are on (view.configure), by the node's name, for a button. `open`: that node is to be opened, which the shell does.
// One without a button in the bar (view.launcher: false) and without such a node has its `state` there too, as its own page has it, and
// `call`: an operation of that page, without arguments. One with such a node has of its state `in_settings` alone, if it says that.
bool Registry::settingsOf(const QVariantMap& given, NodeModel::Answer answer) {
    for (const auto& [id, entry] : entries_) {
        if (!entry->plugin || entry->plugin->name != given["name"].toString()) continue;
        const auto node = entry->plugin->ui["configure"].toString();
        if (given.contains("open")) {
            const bool can = !node.isEmpty() && (entry->state == State::Ready || entry->state == State::Active);
            if (can) QMetaObject::invokeMethod(this, [this, id, node] { emit configureAt(id, node); }, Qt::QueuedConnection);
            answer(true, {{"done", can}});
            return true;
        }
        QVariantMap panel;
        if (!node.isEmpty()) {
            auto items = entry->plugin->ui["menu"].toObject()["items"].toArray();
            for (const auto& step : node.split('/'))
                for (const auto& item : std::exchange(items, {}))
                    if (item.toObject()["id"] == step) {
                        panel = {{"name", item.toObject()["name"].toString()}};
                        items = item.toObject()["items"].toArray();
                        break;
                    }
        }
        auto* model = qobject_cast<NodeModel*>(entry->model.get());
        const bool inner = model && this->inner(*entry) && (entry->state == State::Ready || entry->state == State::Active);
        if (given.contains("call")) return inner && model->ask(given["call"].toString(), {}, std::move(answer));
        if (entry->plugin->settings.isEmpty()) {
            if (panel.isEmpty() && !inner) return false;
            QVariantMap all{{"declared", QVariantList()}, {"settings", QVariantMap()}};
            if (!panel.isEmpty()) all["panel"] = panel;
            if (inner && model->available()) all["state"] = model->state();
            // With a button to its page, only what it means to be said beside that button (`in_settings`), if anything
            else if (!panel.isEmpty() && model && model->available() && model->state().contains("in_settings"))
                all["state"] = QVariantMap{{"in_settings", model->state()["in_settings"]}};
            answer(true, all);
            return true;
        }
        const bool set = given.contains("set");
        return model && model->ask(set ? "settings_set" : "settings", given["set"].toMap(), [answer = std::move(answer), declared = entry->plugin->settings.toVariantList(), panel](bool came, QVariantMap reply) {
            reply["declared"] = declared;
            if (!panel.isEmpty()) reply["panel"] = panel;
            answer(came, reply);
        });
    }
    return false;
}

QQuickItem* Registry::present(const QString& id, const QString& kind) {
    auto* entry = find(id);
    if (!entry || (entry->state != State::Ready && entry->state != State::Active) || entry->creatingPanel)
        return nullptr;
    const bool faces = entry->simple && (kind == "full" || kind == "pane");
    auto* component = faces || kind == "full" ? entry->face() : kind == "card" ? entry->card.get() : kind == "pane" ? entry->pane.get() : nullptr;
    // A plugin has a settings panel when it declares settings: one for all, from the catalog.
    std::optional<QQmlComponent> settings;
    const auto declared = entry->plugin ? entry->plugin->settings.toVariantList() : QVariantList();
    if (kind == "settings" && !declared.isEmpty()) {
        settings.emplace(entry->engine.get());
        settings->loadFromModule("IVX.Catalog", "Settings");
        component = &*settings;
    }
    bool page = false;
    if (entry->plugin)
        for (const auto& p : entry->meta["ui"].toObject()["presentations"].toArray()) page |= p.toObject()["kind"] == kind && p.toObject()["web"].toBool();
    if (!component && !page) return nullptr;
    const auto before = entry->state;
    const auto guard = entry->model->dispatch();
    QScopedValueRollback creating(entry->creatingPanel, true);
    const auto model = QVariant::fromValue(static_cast<QObject*>(entry->model.get()));
    QVariantMap given{{"model", model}};
    if (settings) given.insert({{"plugin", id}, {"settings", declared}});
    QString why;
    const bool moves = page && entry->meta["ui"].toObject()["moves"].toBool();
    std::unique_ptr<QObject> object;
    if (moves && entry->moving) {
        QMetaObject::invokeMethod(entry->moving.get(), "leave");
        entry->moving->setProperty("kind", kind);
        entry->moving->setVisible(true);
    } else {
        object.reset(page ? web_->make(entry->engine.get(), *entry->plugin, kind, entry->model.get(), [this](const auto& given, auto answer) { return settingsOf(given, std::move(answer)); }, [this](const auto& plugin, const auto& face) { return picture(plugin, face); }, [this](const auto& plugin) { return titled(plugin); }, &why)
                          : component->createWithInitialProperties(given));
        if (moves && entry->state == before) entry->moving.reset(qobject_cast<QQuickItem*>(object.release()));
    }
    if (entry->state != before) return nullptr;
    auto* item = moves ? entry->moving.get() : qobject_cast<QQuickItem*>(object.get());
    if (!item) {
        const auto error = object ? QString("Expected a Qt Quick item") : page ? why : component->errorString();
        object.reset();
        entry->fail(error);
        return nullptr;
    }
    // The page of the settings shows the others too, and so hears that one of them changed (Page.qml).
    if (page && kind == "settings") connect(this, &Registry::changed, item, [item] { QMetaObject::invokeMethod(item, "others"); });
    // Made of the catalog: Core draws the ground and the head around it.
    if (entry->plugin && item->inherits("QQuickFlickable") && item->property("line").isValid()) {
        QQmlComponent around(entry->engine.get());
        around.loadFromModule("IVX.Catalog", "Frame");
        const auto ui = entry->meta["ui"].toObject();
        QStringList scene;  // its pictures, one after the other
        for (int n = 1; !ui["scene"].isUndefined(); ++n) {
            const auto file = QString("/qt/qml/IVX/Catalog/scenes/%1/%2.webp").arg(ui["scene"].toString()).arg(n);
            if (!QFile::exists(":" + file)) break;
            scene << "qrc:" + file;
        }
        bool compact = false, headless = false, edge = false;
        for (const auto& p : ui["presentations"].toArray())
            if (p.toObject()["kind"] == kind) {
                compact = p.toObject()["compact"].toBool();
                headless = !p.toObject()["head"].toBool(true);
                edge = p.toObject()["edge"].toBool();
            }
        std::unique_ptr<QObject> made(around.createWithInitialProperties(
            {{"plugin", id}, {"title", ui["name"].toString()}, {"icon", ui["icon"].toString()}, {"kind", kind}, {"model", model},
             {"content", QVariant::fromValue(item)}, {"scene", scene}, {"cutAt", ui["focus"].toString()}, {"compact", compact}, {"headless", headless}, {"edge", edge},
             {"page", page && kind == "settings"}}));
        auto* frame = qobject_cast<QQuickItem*>(made.get());
        if (!frame) {
            object.reset();
            entry->fail(around.errorString());
            return nullptr;
        }
        connect(frame, SIGNAL(restart()), this, SLOT(restartPressed()));
        if (object) object.release()->setParent(frame);
        object = std::move(made);
        item = frame;
    } else if (faces) {     // a look of its own: nothing is drawn around it, and it can still be exchanged
        QQmlComponent around(entry->engine.get());
        around.loadFromModule("IVX.Catalog", "Bare");
        std::unique_ptr<QObject> made(around.createWithInitialProperties({{"content", QVariant::fromValue(item)}}));
        auto* bare = qobject_cast<QQuickItem*>(made.get());
        if (!bare) {
            object.reset();
            entry->fail(around.errorString());
            return nullptr;
        }
        object.release()->setParent(bare);
        object = std::move(made);
        item = bare;
    }
    if (faces) item->setProperty("simple", component == entry->simple.get());
    (kind == "pane" ? entry->aside : entry->panel).reset(item);  // replaces the item presented before, if any
    object.release();
    if (kind == "pane") entry->panel.reset();
    else if (moves) leavePane(id);
    entry->park();
    // Destroying the previous QML panel can synchronously initiate teardown.
    if (entry->state != before) return nullptr;
    if (before != State::Active) entry->transition(State::Active);
    return item;
}

void Registry::leavePane(const QString& id) {
    auto* entry = find(id);
    if (!entry || !entry->aside) return;
    const auto guard = entry->model->dispatch();
    // Hidden while it still has a window: the engine tells a page that it is not seen only then.
    if (entry->moving && entry->aside->isAncestorOf(entry->moving.get())) entry->moving->setVisible(false);
    entry->aside.reset();
    entry->park();
    entry->model->fold(false);
}

void Registry::leaveCard(const QString& id) {
    auto* entry = find(id);
    if (!entry || !entry->aside || !entry->panel) return;
    const auto guard = entry->model->dispatch();
    entry->panel.reset();
}

void Registry::fold(const QString& id, bool folded) {
    auto* entry = find(id);
    if (!entry || !entry->model) return;
    const auto guard = entry->model->dispatch();
    entry->model->fold(folded);
}

void Registry::give(const QString& id, const QString& room) {
    auto* entry = find(id);
    if (!entry || !entry->model) return;
    const auto guard = entry->model->dispatch();
    entry->model->give(room);
    const QPointer<QQuickItem> around = entry->aside ? entry->aside.get() : entry->panel.get();
    const auto simple = around ? around->property("simple") : QVariant();
    if (!entry->simple || entry->creatingPanel || !simple.isValid() || simple.toBool() == (room == "third")) return;  // a card, or the right one
    QScopedValueRollback creating(entry->creatingPanel, true);
    auto* component = entry->face();
    std::unique_ptr<QObject> made(component->createWithInitialProperties({{"model", QVariant::fromValue(static_cast<QObject*>(entry->model.get()))}}));
    auto* face = qobject_cast<QQuickItem*>(made.get());
    if (!face || !around) {
        if (around) entry->fail(component->errorString());
        return;
    }
    auto* was = around->property("content").value<QQuickItem*>();
    made.release()->setParent(around);
    around->setProperty("simple", room == "third");
    around->setProperty("content", QVariant::fromValue(face));
    QMetaObject::invokeMethod(around, "take");
    if (was) was->setVisible(false), was->deleteLater();
}

void Registry::showView(const QString& id, const QString& view) {
    auto* entry = find(id);
    if (!entry || !entry->model) return;
    const auto guard = entry->model->dispatch();
    entry->model->showView(view);
}

bool Registry::deactivate(const QString& id) {
    auto* entry = find(id);
    if (!entry || (entry->state != State::Active && entry->state != State::Ready &&
                   entry->state != State::Starting)) return false;
    entry->stop(State::Registered);
    return true;
}

bool Registry::setEnabled(const QString& id, bool enabled) {
    auto* entry = find(id);
    if (!entry || entry->goes || entry->state == State::Stopping) return false;
    if (enabled == (entry->state != State::Disabled)) return true;
    entry->error.clear();
    if (enabled) entry->transition(State::Registered);
    else entry->stop(State::Disabled);
    return true;
}

bool Registry::remove(const QString& id) {
    const auto current = state(id);
    if (current != State::Registered && current != State::Failed && current != State::Disabled)
        return false;
    entries_.erase(id);
    notify();
    return true;
}

}  // namespace ivx
