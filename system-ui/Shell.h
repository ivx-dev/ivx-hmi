#pragma once

#include "Reference.h"
#include "Appearance.h"
#include "AudioHost.h"
#include "DialScreens.h"
#include "Dials.h"
#include "FeatureModel.h"
#include "Keyboard.h"
#include "LayoutManager.h"
#ifdef IVX_PANE_RULES
#include "PaneKeeper.h"
#endif
#include "PersonaComponent.h"
#include "PresentationHost.h"
#include "Registry.h"
#include "ScreenByWord.h"
#include "Visits.h"
// The SITL radio feature (feature apps given on the command line) needs ivx's
// generated wire library and the Radio scaffold; the shipped shell starts with
// no feature apps and is built without it (IVX_FEATURE_RADIO off).
#ifdef IVX_FEATURE_RADIO
#include "radio-backend/Projection.h"
#endif
#include <QFile>
#include <QJsonDocument>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQuickWindow>

namespace ivx::ui {

// The host process: IVI Core, L8 (the deterministic reference, linked in for
// now), the audio service's client, and the L7 System UI (registry model, layout, presentation host, QML).
struct Shell {
#ifdef IVX_FEATURE_RADIO
    // SITL scope of the Radio snapshot contract, shared by every radio-provider feature.
    static constexpr radio::Request scope{4, 7, 2, 1};
#endif

    Registry core;
    FeatureModel features{core};
    LayoutManager layout;
    std::unique_ptr<experience::Reference> experience = std::make_unique<experience::Reference>();
#ifdef IVX_FEATURE_RADIO
    QHash<QString, QPointer<radio::Projection>> radios;  // feature -> live projection
#endif
    PresentationHost host{core, features, layout, *experience,
                          [this](const QJsonObject& manifest, QStringList& dependencies)
                              -> std::unique_ptr<SnapshotModel> {
#ifdef IVX_FEATURE_RADIO
        // Bound by provider: every Radio-snapshot feature uses the same projection.
        if (manifest["provider"] != "radio") return nullptr;
        dependencies = {"Radio.Snapshot"};
        auto model = std::make_unique<radio::Projection>(scope);
        radios[manifest["id"].toString()] = model.get();
        return model;
#else
        (void)this;
        (void)manifest;
        (void)dependencies;
        return nullptr;  // no provider feature in this build
#endif
    }};
    // AUD, in its own service or (host tests) in this process: L7's master control
    // goes to it directly; L8 observes it and sends it context, both ways observations.
    AudioHost audio{qEnvironmentVariable("IVX_AUDIO_BACKEND", "simulated"),  // chosen at start
                    qEnvironmentVariable("IVX_AUDIO_SOCKET")};
    QMetaObject::Connection audioContext = QObject::connect(&host, &PresentationHost::changed, &audio,
        [this] { audio.observe(host.projection()); });
    QMetaObject::Connection turned = QObject::connect(&host, &PresentationHost::turnedToHer, &audio, [this] { audio.turnedTo("nina"); });
    bool audioLinked = (audio.setExperience(experience.get()), true);
    Dials dials{host, audio};
    QMetaObject::Connection configured = QObject::connect(&core, &Registry::configure, &host, [this](const QString& id) { host.settings(id, "settings"); });
    QMetaObject::Connection configuredAt = QObject::connect(&core, &Registry::configureAt, &host, &PresentationHost::configure);
    bool dialsRest = (qEnvironmentVariableIntValue("IVX_DIALS_REST") > 0 ? dials.restBetween(qEnvironmentVariableIntValue("IVX_DIALS_REST")) : void(), true);
    ScreenByWord screen{core, host, features, layout};
    Visits visits{core, host, features};
    // Day or night: the Theme follows it in QML (Main.qml), IVI Core carries it to the catalog and to every page.
    Appearance appearance;
    QMetaObject::Connection painted = QObject::connect(&appearance, &Appearance::changed, &core, [this] { core.setMode(appearance.mode()); });
    bool paintedFirst = (core.setMode(appearance.mode()), true);
    DialScreens dialScreens{host, audio, features, appearance};
    QMetaObject::Connection dialed = QObject::connect(&dialScreens, &DialScreens::moved, &host, [this](Dial move, qint64 made) { dials.told(move, made); });
#ifdef IVX_PANE_RULES
    std::unique_ptr<PaneKeeper> pane;  // the left pane's rules; none: its plugins open in the middle
    bool usePane(const QString& rules, double seconds = 10) {  // before load()
        pane = std::make_unique<PaneKeeper>(host, features, rules, seconds);
        return pane->stands();
    }
#endif
    PersonaComponent persona;  // Nina: mandatory, started with L8, not discovered by Core
    // Contract 4: she tells the person's look and the car's day or night.
    QMetaObject::Connection looked = QObject::connect(&persona, &PersonaComponent::looked, &appearance, &Appearance::choose);
    QMetaObject::Connection sensed = QObject::connect(&persona, &PersonaComponent::daynight, &appearance, &Appearance::sense);
    bool hasPersona = false;
    QQmlApplicationEngine engine;
    QQuickWindow* window = nullptr;
    std::unique_ptr<Keyboard> keyboard;

    // The persona component's manifest (contract ivx.persona/1). Optional only
    // for tests of the System UI alone; the product always has one. A refused
    // manifest still configures the component, in its "invalid" state: the
    // System UI runs on without Nina and her region says she is unavailable.
    bool usePersona(const QString& manifestPath, QString* error = nullptr) {
        core.withholdEnvironment({"NINA_"});  // her credentials never reach a feature backend
        hasPersona = true;
        return persona.load(manifestPath, error);
    }

    static QJsonObject manifest(const QString& path) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) return {};
        return QJsonDocument::fromJson(file.readAll()).object();
    }

    // A feature package: <dir>/manifest.json, its app library and backend executable.
    bool discover(const QString& app, const QString& backend, const QString& manifestPath) {
        return core.discover(app, backend, manifest(manifestPath));
    }

    bool load() {
        engine.setInitialProperties({{"host", QVariant::fromValue<QObject*>(&host)},
                                     {"features", QVariant::fromValue<QObject*>(&features)},
                                     {"layout", QVariant::fromValue<QObject*>(&layout)},
                                     {"appearance", QVariant::fromValue<QObject*>(&appearance)},
                                     {"dials", QVariant::fromValue<QObject*>(&dialScreens)},
                                     {"persona", QVariant::fromValue<QObject*>(hasPersona ? &persona : nullptr)}});
        engine.loadFromModule("IVX.SystemUI", "Main");
        if (engine.rootObjects().isEmpty()) return false;
        window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        if (!window) return false;
        host.attach(window->contentItem());
        dialScreens.watch(window);
        keyboard = std::make_unique<Keyboard>(host, layout, core);
        QObject::connect(keyboard.get(), &Keyboard::turnedToHer, &audio, [this] { audio.turnedTo("nina"); });
        if (hasPersona) {
            persona.bind(window, find(window->contentItem(), "persona.region"));
            host.setPersona(&persona);
            persona.start();
        }
        return true;
    }

    // L8 goes away and a new instance (a new session) takes its place. AUD runs on
    // alone meanwhile; the new L8 is reconciled from a snapshot, nothing replayed.
    void dropExperience() { audio.setExperience(nullptr); }
    void replaceExperience() {
        auto next = std::make_unique<experience::Reference>();
        host.rebind(*next);
        experience = std::move(next);  // the old instance is destroyed here
        audio.setExperience(experience.get());
    }

    QQuickItem* item(const QString& name) const {
        return window ? find(window->contentItem(), name) : nullptr;
    }

#ifdef IVX_FEATURE_RADIO
    // SITL provider fixture: a sample for one feature's projection, valid for ttl.
    bool inject(const QString& feature, uint64_t sequence, uint32_t hz, uint64_t ttl = 10000000000) {
        auto model = radios.value(feature);
        if (!model) return false;
        const auto now = SnapshotModel::steadyNow();
        model->inject({system_ivxapi_Reason_Reason_OK, scope.service_epoch, scope.provider_session,
                       scope.profile_session, scope.target, sequence, sequence, hz, now, now + ttl});
        return true;
    }
#endif
};

}  // namespace ivx::ui
