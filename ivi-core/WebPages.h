#pragma once

#include "Plugin.h"

#include <memory>

class QObject;
class QQmlEngine;
class QQuickItem;

namespace ivx {

// The panels that are pages: `view: {web: true}`, the plugin's folder web/ in a web view, inside the Frame of every
// other panel. No web engine shows here: web/ is the other side, and a build without it has no such panels.
class WebPages {
public:
    virtual ~WebPages() = default;
    // A Content of the catalog with the page in it; `kind` is card or full. Null with the reason. The model outlives it.
    virtual QQuickItem* make(QQmlEngine* engine, const PluginManifest& plugin, const QString& kind, QObject* model, QString* error) = 0;
};
constexpr auto WebView = "web-view/1";  // in `needs` of a plugin with a page, and in what the device offers

// Before the application object, and once: a program that shows pages calls it first.
void prepareWebPages();
std::unique_ptr<WebPages> makeWebPages();

}  // namespace ivx
