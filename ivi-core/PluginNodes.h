#pragma once

#include "Car.h"
#include "Dial.h"
#include "Plugin.h"
#include "../plugins/common/ViewLink.h"

#include <functional>
#include <memory>

namespace ivx {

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
    // From here on plugins find Core. Once; false with the reason: there is no such transport.
    virtual bool serve(QString* error) = 0;
    // Null with the reason.
    virtual std::unique_ptr<View> load(const PluginManifest& plugin, ViewLink* link, QString* error) = 0;

    // On the node's thread: this plugin's process says that it is there.
    std::function<void(uint32_t id, const QString& start)> attached;
    // On a thread of its own, once this serves: whether the car stands, at each change; before the first it is not known.
    std::function<void(CarState)> car;
    // On a node's thread, once this serves: a dial was moved.
    std::function<void(Dial)> dial;
};

// Null in a build without Theia.
std::unique_ptr<PluginNodes> makePluginNodes();

}  // namespace ivx
