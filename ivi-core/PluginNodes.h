#pragma once

#include "Car.h"
#include "Dial.h"
#include "Plugin.h"
#include "Screen.h"
#include "../plugins/common/ViewLink.h"

#include <functional>
#include <map>
#include <memory>

namespace ivx {

// A plugin's process, as Theia's supervisor has it.
struct PluginProcess {
    bool stopped = false;     // it does not run, and nobody starts it by himself
    uint32_t failures = 0;    // when the supervisor has given it up: how often it ended
    bool overMemory = false;  // the last time it ended, it was over its limit of memory
    bool operator==(const PluginProcess& o) const {
        return stopped == o.stopped && failures == o.failures && overMemory == o.overMemory;
    }
};

// A plugin of this car as the Plugins card of the settings page has it (ivx manifests/ivi_core.art, CarPlugin).
struct CarPlugin {
    QString name, version, category, about, state, why;
    bool process = false, settings = false, removable = true;
    QString avatar = {};  // the file of its small picture; empty: it has none
    QString title = {};   // its name for a person, its view's title; empty: it has no view
};

// What Nina's ear is for while the on-screen keyboard is up: for her as always, for the field in focus (its voice key), or for nobody (a secret).
enum class Hearing { Off, On, None };

// IVI Core on Theia's transport: its own node, that plugins attach to, and the view
// nodes it loads. No Theia shows here: node/ is the other side, and a build without it
// has no such plugins. Called on the Qt thread.
class PluginNodes {
public:
    struct View {
        virtual ~View() = default;  // unloads it: waits for its handler, about half a second
    };
    virtual ~PluginNodes() = default;

    // Why the file is not this plugin's view for this process; empty: it is. Read, not run.
    virtual QString problem(const PluginManifest& plugin) const = 0;
    // Who may attach.
    virtual void know(const PluginManifest& plugin) = 0;
    // It may not any more: the plugin was taken out, or another version of it comes.
    virtual void forget(const PluginManifest&) {}
    // From here on plugins find Core. Once; false with the reason: there is no such transport.
    virtual bool serve(QString* error) = 0;
    // Null with the reason.
    virtual std::unique_ptr<View> load(const PluginManifest& plugin, ViewLink* link, QString* error) = 0;

    // Asked of Nina's core; returns at once.
    virtual void hear(Hearing) {}

    // The supervisor is asked to start this plugin's process again.
    virtual void restart(uint32_t id) = 0;

    // On a thread of its own, once this serves: the plugins' processes by the plugins' ids, at each change. One that
    // the supervisor does not have is not among them.
    std::function<void(const std::map<uint32_t, PluginProcess>&)> processes;
    // On the node's thread: this plugin's process says that it is there.
    std::function<void(uint32_t id, const QString& start, const QString& nina)> attached;  // nina: why she does not take it
    // On a thread of its own, once this serves: whether the car stands, at each change; before the first it is not known.
    std::function<void(CarState)> car;
    // On threads of their own, once this serves: what was heard for the field, the sentence so far or (final) all of it; and that the
    // hearing for it has ended, or could not begin; why: a sentence for the person, or nothing.
    std::function<void(const QString& text, bool final)> dictated;
    std::function<void(bool on, const QString& why)> dictation;
    // On a node's thread, once this serves: a dial was moved.
    std::function<void(Dial)> dial;
    // On a node's thread, once this serves: Nina asks something of the screen. The answer comes on the Qt thread.
    std::function<void(const Screen::Wish&, Screen::Answer)> asked;
    virtual void screen(const Screen&) {}  // what stands there, at each change
    virtual void plugins(const std::vector<CarPlugin>&) {}  // the car's plugins, at each change
    virtual QByteArray offered(const QString&) const { return {}; }  // the small picture of a plugin that the marketplace offers, by its name
    virtual QString titled(const QString&) const { return {}; }  // and its name for a person
    // On the node's thread, once this serves: a person asked it on the Plugins card; else than to configure: to restart.
    std::function<void(const QString& plugin, bool configure)> pluginAsked;
    // The installer has laid a plugin ("add"), another version of it ("replace"), or takes it away ("remove"). `done` is called once, on
    // any thread, with the reason when it could not be; empty: it is done.
    // `anew`: it takes a new start of the System UI (view.restart).
    std::function<void(const QString& what, const QString& name, std::function<void(const QString& why, bool anew)> done)> live;
};

// Null in a build without Theia.
std::unique_ptr<PluginNodes> makePluginNodes();

}  // namespace ivx
