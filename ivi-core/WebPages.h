#pragma once

#include "Plugin.h"

#include <QRegularExpression>
#include <QVariantMap>
#include <functional>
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
    // The hosts of all plugins that were found, once and before the first page: the engine is told them as it starts, and
    // connects to no other whatever asks for it. So a plugin that is installed later has its hosts from IVI Core's next start.
    virtual void reach(const QStringList& hosts) = 0;
    // For the page of the settings: what a person can set of another plugin of this car, {name}, and set it, {name, set: {key:
    // value}}. False: it is not there, or has nothing to set. The reply is the plugin's own (SettingsView.h), and `declared`.
    using Other = std::function<bool(const QVariantMap& given, std::function<void(bool came, const QVariantMap& reply)> answer)>;
    // For the same page: a plugin's small picture, or the large one of a person that is that plugin, as they wear `face` (Registry).
    using Pictures = std::function<QByteArray(const QString& plugin, const QString& face)>;
    // And its name for a person, where it says one.
    using Titles = std::function<QString(const QString& plugin)>;
    // A Content of the catalog with the page in it; `kind` is card or full. Null with the reason. The model outlives it.
    virtual QQuickItem* make(QQmlEngine* engine, const PluginManifest& plugin, const QString& kind, QObject* model, const Other& other, const Pictures& pictures, const Titles& titles, QString* error) = 0;
};
// A host as it may stand among the engine's arguments: a name, or "*." and a name of two parts or more ("*.com" is half the
// network), and nothing that means something there.
inline bool plainHost(const QString& host) {
    static const QRegularExpression plain("\\A(\\*\\.[A-Za-z0-9-]+\\.)?[A-Za-z0-9-]+(\\.[A-Za-z0-9-]+)*\\z");
    return plain.match(host).hasMatch();
}
constexpr auto WebView = "web-view/1";  // in `needs` of a plugin with a page, and in what the device offers

// Before the application object, and once: a program that shows pages calls it first.
void prepareWebPages();
std::unique_ptr<WebPages> makeWebPages();
// Nina speaks or hears now (her persona's state): the pages' collection of their memory waits until she does not (bugs.md #16).
// Without pages, or before the first, it does nothing.
void pagesHearHer(bool speaksOrHears);

}  // namespace ivx
