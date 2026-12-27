#pragma once

// IVI Core's node without Theia, for the tests: a plugin's view library is loaded as Core loads a view node, and the test is
// the plugin's node. It tells the plugin's state, answers its calls, and says what the supervisor says. Called on the Qt thread.
#include "PluginNodes.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QPluginLoader>
#include <map>
#include <vector>

// A test's view library: a Qt plugin with this IID and the metadata {"plugin": NAME}, its QML in its resources.
constexpr auto TestViewIid = "org.ivx.hmi.View/1";

struct Nodes : ivx::PluginNodes {
    // What the plugin's node has, by its name; a view loaded later reads it, as a view node reads its plugin's state.
    struct Plugin {
        uint32_t id = 0;
        bool up = false;
        QString start;
        quint64 revision = 0;
        QVariantMap state;
        ivx::ViewLink* link = nullptr;  // while its view is loaded
        QVariantMap answer;             // to every call
        bool answers = true;            // false: calls stay unanswered
    };
    std::map<QString, Plugin> plugins_;
    QStringList calls;  // "NAME OPERATION {arguments}", in order
    std::vector<uint32_t> restarted;

    QString problem(const ivx::PluginManifest& plugin) const override {
        const auto metadata = QPluginLoader(plugin.library).metaData();
        if (metadata["IID"] != TestViewIid) return QString("view.library is not an ") + TestViewIid;
        if (metadata["MetaData"].toObject()["plugin"] != plugin.name) return "view.library belongs to another plugin";
        return {};
    }
    void know(const ivx::PluginManifest& plugin) override { plugins_[plugin.name].id = plugin.id; }
    bool serve(QString*) override { return true; }
    void restart(uint32_t id) override { restarted.push_back(id); }

    struct Loaded : View {
        Nodes* nodes;
        QString name;
        ivx::ViewLink* link;
        QPluginLoader library;
        Loaded(Nodes* nodes, const ivx::PluginManifest& plugin, ivx::ViewLink* link)
            : nodes(nodes), name(plugin.name), link(link) {
            library.setLoadHints({});  // before the file is named, or Qt keeps the library for good
            library.setFileName(plugin.library);
        }
        ~Loaded() override {
            link->wake = nullptr;
            if (auto& p = nodes->plugins_[name]; p.link == link) p.link = nullptr;
            library.unload();  // as Theia's NodeLibrary
        }
    };
    std::unique_ptr<View> load(const ivx::PluginManifest& plugin, ivx::ViewLink* link, QString* error) override {
        auto out = std::make_unique<Loaded>(this, plugin, link);
        if (!out->library.load()) {  // its resources: the QML that Core loads next
            *error = out->library.errorString();
            return nullptr;
        }
        auto& p = plugins_[plugin.name];
        p.link = link;
        link->wake = [this, name = plugin.name] { drain(name); };
        if (p.up) link->reached(true), link->told(p.start, p.revision, p.state, true);
        return out;
    }

    // The test as the plugin's node. A new start attaches first, as a plugin's process does.
    static QVariantMap stateOf(quint64 revision, const QString& what) { return {{"state", what}, {"revision", revision}}; }
    void start(const QString& name, const QString& start, quint64 revision, const QString& what) {
        auto& p = plugins_[name];
        p.up = true, p.start = start, p.revision = revision, p.state = stateOf(revision, what);
        attached(p.id, start, {});
        if (p.link) p.link->reached(true), p.link->told(start, revision, p.state, true);
    }
    void event(const QString& name, quint64 revision, const QString& what) {
        auto& p = plugins_[name];
        p.revision = revision, p.state = stateOf(revision, what);
        if (p.link) p.link->told(p.start, revision, p.state, false);
    }
    void kill(const QString& name) {  // its process ends: the view node no longer reaches it
        auto& p = plugins_[name];
        p.up = false;
        if (p.link) p.link->reached(false);
    }
    int count(const QString& prefix) const { return int(std::count_if(calls.begin(), calls.end(), [&](const QString& c) { return c.startsWith(prefix); })); }

private:
    void drain(const QString& name) {
        auto& p = plugins_[name];
        if (!p.link) return;
        for (ivx::ViewCall call; p.link->next(&call);) {
            calls << name + " " + call.operation + " " + QJsonDocument(QJsonObject::fromVariantMap(call.arguments)).toJson(QJsonDocument::Compact);
            if (p.answers) p.link->answered(call.id, p.up, p.up ? p.answer : QVariantMap{});
        }
    }
};
