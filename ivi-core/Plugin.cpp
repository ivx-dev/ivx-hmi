#include "Plugin.h"
#include "WebPages.h"
#include "Yaml.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>
#include <functional>
#include <optional>
#include <stdexcept>

namespace ivx {
namespace {

#if defined(__x86_64__)
constexpr auto Machine = "x86_64";
#elif defined(__aarch64__)
constexpr auto Machine = "aarch64";
#else
#error "no view/<machine> name for this architecture"
#endif

// The first rule broken ends the reading; its text is the refusal.
struct Refusal : std::runtime_error {
    explicit Refusal(const QString& why) : std::runtime_error(why.toStdString()) {}
};

bool matches(const QString& text, const char* pattern) {
    return QRegularExpression(QString("\\A(?:%1)\\z").arg(pattern)).match(text).hasMatch();
}

constexpr auto Name = "[a-z][a-z0-9-]{0,63}";

QString string(const QJsonObject& map, const QString& key, const QString& where, const char* pattern) {
    const auto value = map[key];
    if (value.isUndefined()) throw Refusal(where + key + " is missing");
    if (!value.isString() || !matches(value.toString(), pattern)) throw Refusal(where + key + " is not valid");
    return value.toString();
}

QJsonObject object(const QJsonValue& value, const QString& where, const QStringList& known) {
    if (!value.isObject()) throw Refusal(where + " must be a mapping");
    const auto map = value.toObject();
    for (const auto& key : map.keys())
        if (!known.contains(key)) throw Refusal("unknown key " + where + "." + key);
    return map;
}

QJsonArray array(const QJsonValue& value, const QString& where) {
    if (value.isUndefined()) return {};
    if (!value.isArray()) throw Refusal(where + " must be a list");
    return value.toArray();
}

QStringList strings(const QJsonValue& value, const QString& where, const char* pattern) {
    QStringList out;
    for (const auto& item : array(value, where)) {
        if (!item.isString() || !matches(item.toString(), pattern))
            throw Refusal(where + ": not valid: " + item.toVariant().toString());
        if (out.contains(item.toString())) throw Refusal(where + ": twice: " + item.toString());
        out.append(item.toString());
    }
    return out;
}

QJsonObject mapping(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) throw Refusal("cannot read " + QFileInfo(path).fileName());
    QString error;
    const auto root = parseYaml(file.read(65537), &error);
    if (!root) throw Refusal(QFileInfo(path).fileName() + " " + error);
    if (!root->isObject()) throw Refusal(QFileInfo(path).fileName() + " must be a mapping");
    return root->toObject();
}

// The roles of `audio: {role}` or `audio: {roles: [..]}`, one of the two; none without `audio`.
// Nina's voice is a part of its own: Assistant beside another role is refused.
QStringList roles(const QJsonObject& service, const QString& where) {
    if (!service.contains("audio")) return {};
    const auto audio = object(service["audio"], where + "audio", {"role", "roles"});
    if (audio.contains("role") == audio.contains("roles")) throw Refusal(where + "audio: role or roles, one of the two");
    if (audio.contains("role")) return {string(audio, "role", where + "audio.", "[A-Z][A-Za-z]*")};
    const auto out = strings(audio["roles"], where + "audio.roles", "[A-Z][A-Za-z]*");
    if (out.isEmpty()) throw Refusal(where + "audio.roles is empty");
    if (out.size() > 1 && out.contains(Assistant)) throw Refusal(where + "audio.roles: Assistant is a part of its own");
    return out;
}

QString named(const QStringList& roles) { return roles.isEmpty() ? QString("none") : roles.join(", "); }

QJsonObject descriptor(const QString& name, const QJsonObject& view) {
    QJsonArray presentations;
    QSet<QString> ids, kinds;
    for (const auto& value : array(view["presentations"], "view.presentations")) {
        const auto p = object(value, "view.presentations[]", {"id", "kind", "size", "compact", "head", "edge", "web", "folded", "on_full", "parked", "priority", "reach", "page", "before"});
        const auto id = string(p, "id", "view.presentations[].", "[a-z][a-z0-9_]*");
        const auto kind = string(p, "kind", "view.presentations[].", "card|full|pane|settings");
        if (ids.contains(id)) throw Refusal("view.presentations: twice: " + id);
        if (kinds.contains(kind)) throw Refusal("view.presentations: more than one " + kind);
        ids.insert(id);
        kinds.insert(kind);
        QJsonObject out{{"id", name + "." + id}, {"kind", kind}};
        if (kind == "card") {
            if (p.contains("compact")) {
                if (!p["compact"].isBool()) throw Refusal("view.presentations: compact must be true or false");
                out["compact"] = p["compact"];
            }
            if (p.contains("size")) out["size"] = string(p, "size", "view.presentations[].", "half");
        } else {
            for (const auto* key : {"size", "compact"})
                if (p.contains(key)) throw Refusal(QString("view.presentations: only a card has a %1").arg(key));
        }
        if (p.contains("head")) {
            if ((kind != "full" && kind != "pane") || !p["head"].isBool()) throw Refusal("view.presentations: head is true or false, of a full one or a pane");
            out["head"] = p["head"];
        }
        if (p.contains("edge")) {
            if (p["edge"] != true || p["head"].toBool(true)) throw Refusal("view.presentations: edge is true, with head: false, or not there");
            out["edge"] = true;
        }
        if ((kind == "pane") != p.contains("folded")) throw Refusal("view.presentations: folded is said of a pane, and of nothing else");
        if (kind == "pane") out["folded"] = string(p, "folded", "view.presentations[].", "returns|stays");
        if (p.contains("parked")) {
            if (kind != "pane" || p["parked"] != true) throw Refusal("view.presentations: parked is true, of a pane, or not there");
            out["parked"] = true;
        }
        if (p.contains("on_full")) {
            if (kind != "pane" || p["on_full"] != "fold" || p["folded"] != "stays" || p.contains("parked")) throw Refusal("view.presentations: on_full is fold, of a pane that stays folded and is not parked, or not there");
            out["on_full"] = "fold";
        }
        if (p.contains("priority")) {
            if (kind != "pane" || (p["priority"] != 1 && p["priority"] != 2)) throw Refusal("view.presentations: priority is 1 or 2, of a pane, or not there");
            out["priority"] = p["priority"];
        }
        if (p.contains("reach")) {
            if (kind != "pane" || p["reach"] != "full" || p["folded"] != "stays") throw Refusal("view.presentations: reach is full, of a pane that stays folded, or not there");
            out["reach"] = "full";
        }
        if (p.contains("web")) {
            if (p["web"] != true || view.contains("web")) throw Refusal("view.presentations: web is true, of a view that has qml, or not there");
            if (kind == "settings") throw Refusal("view.presentations: web is of a full one, a pane or a card");
        }
        if (p.contains("web") || view.contains("web")) out["web"] = true;
        if (p.contains("page")) {
            if (kind != "settings" || !out.contains("web")) throw Refusal("view.presentations: page is of a settings one that is a page");
            out["page"] = string(p, "page", "view.presentations[].", "([a-z0-9_-]+/)*[a-z0-9_-]+\\.html(\\?[a-z0-9_=&-]+)?");
        }
        if (p.contains("before")) {
            if (!p.contains("page")) throw Refusal("view.presentations: before is of one with a page");
            out["before"] = string(p, "before", "view.presentations[].", "[a-z0-9_-]+\\.js");
        }
        presentations.append(out);
    }
    if (presentations.isEmpty()) throw Refusal("view.presentations is missing");
    const auto launcher = view["launcher"];
    if (!launcher.isUndefined() && !launcher.isBool()) throw Refusal("view.launcher must be true or false");
    if (launcher.toBool(true) && !kinds.contains("full")) throw Refusal("view.launcher needs a full presentation");
    const auto order = view["order"];
    if (!order.isUndefined() && (!order.isDouble() || order.toInteger(-1) < 0 || order.toInteger(-1) > 1000))
        throw Refusal("view.order must be a whole number from 0 to 1000");
    if (view.contains("focus") && !view.contains("scene")) throw Refusal("view.focus needs a scene");
    QJsonObject out{{"name", string(view, "title", "view.", "[^\\x00-\\x1f]{1,12}")},
            {"icon", view.contains("icon") ? string(view, "icon", "view.", "[a-z][a-z0-9_-]*") : QString("app")},
            {"order", order.toInt(100)}, {"launcher", launcher.toBool(true)}, {"presentations", presentations}};
    if (view.contains("scene"))
        out["scene"] = string(view, "scene", "view.", "agenda|air|asks|explain|fortune|glow|habits|music|news|routines|surprise|timers|weather");
    if (view.contains("focus")) out["focus"] = string(view, "focus", "view.", "(\\d{1,2}|100)% (\\d{1,2}|100)%");
    // Its menu, a tree (ivx-docs IVX-HMI-VIEW §3): the root is the plugin, each node a page of its full presentation or not, to
    // three levels below the root. `menu_of` puts its full page as a node of another's tree. The `views` and `default_view` of
    // before are read as a tree of one level, `view_of` as a `menu_of` under the root. Checked here and given on as one tree;
    // what it means is the System UI's.
    static constexpr auto Id = "[a-z][a-z0-9_-]{0,31}", Called = "[^\\x00-\\x1f]{1,12}";
    if (view.contains("menu") && (view.contains("views") || view.contains("default_view")))
        throw Refusal("view.menu, or views and default_view of before, not both");
    if (view.contains("menu_of") && view.contains("view_of")) throw Refusal("view.menu_of, or view_of of before, not both");
    QSet<QString> seen;
    const std::function<QJsonObject(const QJsonValue&, const QString&, int, bool)> node =
        [&](const QJsonValue& value, const QString& where, int depth, bool root) {
            const auto n = root ? object(value, where, {"card", "items"}) : object(value, where, {"id", "name", "icon", "card", "items"});
            QJsonObject o;
            if (!root) {
                const auto id = string(n, "id", where + ".", Id);
                if (seen.contains(id)) throw Refusal("view.menu: twice: " + id);
                seen.insert(id);
                o["id"] = id;
                o["name"] = string(n, "name", where + ".", Called);
                if (n.contains("icon")) o["icon"] = string(n, "icon", where + ".", Id);
            }
            if (n.contains("card") && !n["card"].isBool()) throw Refusal(where + ".card must be true or false");
            o["card"] = n["card"].toBool(true);
            if (n.contains("items")) {
                if (depth >= 3) throw Refusal("view.menu: more than three levels below the plugin");
                const auto items = array(n["items"], where + ".items");
                if (items.isEmpty()) throw Refusal(where + ".items is empty");
                if (items.size() > 8) throw Refusal(where + ".items: more than 8");
                QJsonArray out;
                for (const auto& item : items) out.append(node(item, root ? "view.menu.items[]" : where + ".items[]", depth + 1, false));
                o["items"] = out;
            }
            return o;
        };
    // A node without a page opens the first below it that has one; one with neither is refused.
    const std::function<bool(const QJsonObject&)> opens = [&](const QJsonObject& n) {
        if (n["card"].toBool()) return true;
        for (const auto& item : n["items"].toArray()) if (opens(item.toObject())) return true;
        return false;
    };
    const std::function<void(const QJsonObject&)> each = [&](const QJsonObject& n) {
        if (!opens(n)) throw Refusal("view.menu: " + (n.contains("id") ? n["id"].toString() : QString("the plugin")) + " has no page and none below it");
        for (const auto& item : n["items"].toArray()) each(item.toObject());
    };
    std::optional<QJsonObject> menu;
    if (view.contains("menu")) {
        menu = node(view["menu"], "view.menu", 0, true);
        if (!menu->contains("items") && !(*menu)["card"].toBool()) throw Refusal("view.menu: the plugin has no page and none below it");
    } else if (view.contains("views")) {
        QJsonArray items;
        QString first;
        const auto views = array(view["views"], "view.views");
        if (views.isEmpty()) throw Refusal("view.views is empty");
        if (view.contains("default_view")) first = string(view, "default_view", "view.", Id);
        for (const auto& value : views) {
            const auto v = object(value, "view.views[]", {"id", "name", "icon"});
            QJsonObject item{{"id", string(v, "id", "view.views[].", Id)}, {"name", string(v, "name", "view.views[].", Called)},
                             {"icon", string(v, "icon", "view.views[].", Id)}};
            if (item["id"] == first) items.prepend(item); else items.append(item);
        }
        if (!first.isEmpty() && items.first().toObject()["id"] != first) throw Refusal("view.default_view is not one of view.views");
        menu = node(QJsonObject{{"card", first.isEmpty()}, {"items", items}}, "view.views", 0, true);
    } else if (view.contains("default_view")) {
        throw Refusal("view.default_view is not one of view.views");
    }
    if (menu) {
        // The page of the settings has its menu at the top bar's Settings, and no launcher of its own.
        const bool settings = kinds.contains("settings") && !kinds.contains("full");
        // Nor has one whose menu is opened from its settings (`configure`): its pages are no button of the top bar.
        const bool configured = view.contains("configure") && !view.contains("menu_of") && !view.contains("view_of");
        if (!settings && !launcher.toBool(true) && !configured) throw Refusal("view.menu is of a plugin with a launcher");
        if (!settings && !kinds.contains("full")) throw Refusal("view.menu needs a full presentation");
        each(*menu);
        out["menu"] = *menu;
    }
    // Where the plugin's own settings are, a node of its menu: the settings page has a button that opens it (Registry::settingsOf).
    // Given on as the node's path, as every other word for a node.
    if (view.contains("configure")) {
        const auto id = string(view, "configure", "view.", Id);
        if (!view.contains("menu")) throw Refusal("view.configure needs view.menu");
        const std::function<QString(const QJsonObject&, const QString&)> path = [&](const QJsonObject& n, const QString& under) -> QString {
            for (const auto& value : n["items"].toArray()) {
                const auto item = value.toObject();
                const auto at = under + item["id"].toString();
                if (item["id"] == id) return at;
                if (const auto below = path(item, at + "/"); !below.isEmpty()) return below;
            }
            return {};
        };
        const auto at = path(*menu, {});
        if (at.isEmpty()) throw Refusal("view.configure is not a node of view.menu");
        out["configure"] = at;
    }
    if (view.contains("menu_of") || view.contains("view_of")) {
        const bool old = view.contains("view_of");
        const QString key = old ? "view_of" : "menu_of";
        const auto v = old ? object(view[key], "view." + key, {"plugin", "id", "name", "icon"})
                           : object(view[key], "view." + key, {"plugin", "under", "id", "name", "icon"});
        QJsonObject o{{"plugin", string(v, "plugin", "view." + key + ".", Name)}, {"under", QString()},
                      {"id", string(v, "id", "view." + key + ".", Id)}, {"name", string(v, "name", "view." + key + ".", Called)}};
        if (v.contains("icon")) o["icon"] = string(v, "icon", "view." + key + ".", Id);
        if (v.contains("under") && !v["under"].toString().isEmpty())
            o["under"] = string(v, "under", "view." + key + ".", "[a-z][a-z0-9_-]{0,31}(/[a-z][a-z0-9_-]{0,31}){0,2}");
        if (o["plugin"] == name) throw Refusal("view." + key + " names another plugin");
        if (launcher.toBool(true)) throw Refusal("view." + key + " is of a plugin with launcher: false: its place is in the other's");
        if (!kinds.contains("full")) throw Refusal("view." + key + " needs a full presentation");  // and, without a launcher, has no menu
        out["menu_of"] = o;
    }
    return out;
}

}  // namespace

bool isAvatar(const QByteArray& bytes) {
    constexpr qsizetype Most = 16 << 10;
    constexpr int Side = 128;
    if (bytes.size() < 30 || bytes.size() > Most || !bytes.startsWith("RIFF") || bytes.mid(8, 4) != "WEBP") return false;
    const auto at = [&](int n) { return int(uchar(bytes[n])); };
    const auto kind = bytes.mid(12, 4);
    int width = 0, height = 0;  // as the format has them, by its three kinds
    if (kind == "VP8 " && bytes.mid(23, 3) == "\x9d\x01\x2a") {
        width = (at(26) | at(27) << 8) & 0x3fff;
        height = (at(28) | at(29) << 8) & 0x3fff;
    } else if (kind == "VP8L" && at(20) == 0x2f) {
        width = 1 + (at(21) | (at(22) & 0x3f) << 8);
        height = 1 + (at(22) >> 6 | at(23) << 2 | (at(24) & 0x0f) << 10);
    } else if (kind == "VP8X" && !(at(20) & 0x02)) {  // that one moves
        width = 1 + (at(24) | at(25) << 8 | at(26) << 16);
        height = 1 + (at(27) | at(28) << 8 | at(29) << 16);
    }
    return width == Side && height == Side;
}

// The keys under `system` that this IVI Core reads; any other is refused. A plugin that uses one younger than the interface number
// is offered only to a car that knows it (market/Market.cpp), and its package asks for it (meta-ivx ivx-plugin-interface.bbclass reads
// this list from here, so it stays a list of words on one line).
QStringList systemKeys() { return {"services", "folders", "memory_mb", "address_families", "units"}; }

PluginRead readPlugin(const QString& directory, const QString& machine) {
    const QFileInfo dir(directory);
    PluginRead out;
    auto& m = out.manifest;
    try {
        const auto root = mapping(dir.filePath() + "/plugin.yaml");
        m.name = string(root, "name", "", Name);
        if (m.name != dir.fileName()) throw Refusal("name " + m.name + " is not the directory's");
        // Before the IVX sections: a plugin for other targets is no fault of its own.
        if (!strings(root["targets"], "targets", "[a-z][a-z0-9-]*").contains("ivx"))
            return {PluginRead::Skipped, "targets does not name ivx", m};
        // The old form, a module served by a plugin host on a socket, is gone (26 December 2026): a plugin's process is a Theia node.
        if (root.contains("module")) throw Refusal("module: that form is gone; a plugin with a process is a node of Theia's, by its id");
        if (const auto id = root["id"]; !id.isUndefined()) {
            if (!id.isDouble() || id.toDouble() != id.toInteger() || id.toInteger() < 1 || id.toInteger() > 65535)
                throw Refusal("id must be a whole number, 1 to 65535");
            m.id = uint32_t(id.toInteger());
        }
        for (const auto& [key, into] : {std::pair{"preinstalled", &m.preinstalled}, {"removable", &m.removable}}) {
            if (!root.contains(key)) continue;
            if (!root[key].isBool()) throw Refusal(QString(key) + " must be true or false");
            *into = root[key].toBool();
        }
        if (!m.removable && !m.preinstalled) throw Refusal("removable: false is of a plugin that is preinstalled");
        m.category = root["category"].toString();
        m.about = root["description"].toString().simplified();
        // It never stops a plugin: one that is not as it should be is not there.
        if (QFile picture(dir.filePath() + "/avatar.webp"); root["avatar"] == "avatar.webp" && !QFileInfo(picture).isSymLink() && picture.size() < 1 << 20 &&
            picture.open(QIODevice::ReadOnly) && isAvatar(picture.readAll()))
            m.avatar = picture.fileName();
        if (root["kind"] == "persona") {
            m.persona = string(object(root["provides"], "provides", {"persona"}), "persona", "provides.", Name);
            if (m.name != "persona-" + m.persona) throw Refusal("a persona's name is persona- and provides.persona");
            if (!m.id) throw Refusal("id is missing");
            for (const auto* part : {"view", "system", "process", "hosts", "settings", "skill"})
                if (root.contains(part)) throw Refusal(QString("a persona has files only, and no ") + part);
            m.version = root["version"].toString();
            m.needs = strings(root["needs"], "needs", "[a-z][a-z0-9-]*/[0-9]+");
            return {PluginRead::Skipped, "a persona: Nina reads it", m};
        }
        if (root.contains("served_by")) {
            m.own = string(root, "served_by", "", "nina|ivi-core") == "ivi-core";
            if (!m.id) throw Refusal("served_by: id is missing");
            for (const auto* part : {"system", "hosts", "settings", "skill"})
                if (root.contains(part)) throw Refusal(QString("served_by: it has no process, and so no ") + part);
            if (m.own) {
                if (root.contains("view")) throw Refusal("served_by: ivi-core is of a plugin without a view");
                m.version = root["version"].toString();
                return {PluginRead::Skipped, "its node is IVI Core's own", m};
            }
            m.served = true;
        }
        // `system` is checked for every plugin of this target, with a view or not.
        if (root.contains("system")) {
            const auto system = object(root["system"], "system", systemKeys());
            if (const auto mb = system["memory_mb"]; !mb.isUndefined()) {
                if (!mb.isDouble() || mb.toDouble() != mb.toInteger() || mb.toInteger() < 8 || mb.toInteger() > 1024)
                    throw Refusal("system.memory_mb must be a whole number, 8 to 1024");
                m.memoryMb = mb.toInt();
            }
            m.folders = strings(system["folders"], "system.folders", "run|state");
            // Beside unix, inet, inet6 and tipc, which every plugin has (plugins/tree.cmake): netlink, for a watch of the network.
            strings(system["address_families"], "system.address_families", "netlink");
            // What one of its own systemd units may open beyond those (plugins/tree.cmake): netlink, bluetooth. Bluetooth only in a
            // package of the car's bundle (ivx's scripts/check_bundle_units).
            if (const auto units = system["units"]; !units.isUndefined()) {
                if (!units.isObject() || units.toObject().isEmpty()) throw Refusal("system.units must be a mapping of units");
                const auto map = units.toObject();
                for (auto it = map.begin(); it != map.end(); ++it) {
                    if (!matches(it.key(), "ivx-[a-z0-9][a-z0-9@._-]*[.](service|socket)"))
                        throw Refusal("system.units: not a unit's name: " + it.key());
                    // Only its own: ivx-NAME.service, ivx-NAME-*, ivx-NAME@*. Another plugin's unit is not its to open wider.
                    if (!matches(it.key(), QString("ivx-%1([-@][a-z0-9@._-]*)?[.](service|socket)").arg(m.name).toUtf8().constData()))
                        throw Refusal("system.units: " + it.key() + " is not a unit of " + m.name + "'s own (ivx-" + m.name + ".service, ivx-" + m.name + "-*, ivx-" + m.name + "@*)");
                    const auto where = "system.units." + it.key();
                    const auto unit = object(it.value(), where, {"address_families"});
                    if (strings(unit["address_families"], where + ".address_families", "netlink|bluetooth").isEmpty())
                        throw Refusal(where + ".address_families names no family");
                }
            }
            for (const auto& value : array(system["services"], "system.services")) {
                const auto s = object(value, "system.services[]", {"name", "version", "provided_by", "audio"});
                const auto name = string(s, "name", "system.services[].", Name);
                if (s["provided_by"] != "image") throw Refusal("system.services " + name + ": provided_by must be image");
                if (!m.services.emplace(name, roles(s, "system.services[].")).second)
                    throw Refusal("system.services: twice: " + name);
            }
        }
        m.hosts = strings(root["hosts"], "hosts", "(\\*\\.)?(?=.*[a-z])([a-z0-9]([a-z0-9-]*[a-z0-9])?\\.)+[a-z0-9]([a-z0-9-]*[a-z0-9])?");
        QSet<QString> keys;
        for (const auto& value : array(root["settings"], "settings")) {
            const auto s = object(value, "settings[]", {"key", "label", "unit", "note"});
            const auto key = string(s, "key", "settings[].", "[a-z][a-z0-9_]{0,30}");
            if (keys.contains(key)) throw Refusal("settings: twice: " + key);
            keys.insert(key);
            m.settings.append(QJsonObject{{"key", key}, {"label", string(s, "label", "settings[].", "[^\\x00-\\x1f]{1,60}")},
                                          {"unit", s.contains("unit") ? string(s, "unit", "settings[].", "[^\\x00-\\x1f]{1,16}") : QString()},
                                          {"note", s.contains("note") ? string(s, "note", "settings[].", "[^\\x00-\\x1f]{1,160}") : QString()}});
        }
        if (!keys.isEmpty() && !m.folders.contains("state"))
            throw Refusal("settings are kept in the folder state, which system.folders does not name");
        m.version = root["version"].toString();
        m.rules = root.contains("skill");
        m.needs = strings(root["needs"], "needs", "[a-z][a-z0-9-]*/[0-9]+");
        if (!root.contains("view")) return {PluginRead::Skipped, "no view", m};
        const auto view = object(root["view"], "view",
                                 {"title", "library", "qml", "presentations", "icon", "scene", "focus", "order", "launcher", "ui", "web", "moves", "look", "one_face", "views", "default_view", "view_of", "menu", "menu_of", "configure", "restart"});
        m.ui = descriptor(m.name, view);
        if (view.contains("restart") && view["restart"] != true) throw Refusal("view.restart is true, or not there");
        m.restart = view.contains("restart");
        if (view.contains("look") && view["look"] != "own") throw Refusal("view.look is own, or not there");
        if (view.contains("one_face") && view["one_face"].toString().trimmed().isEmpty()) throw Refusal("view.one_face says why one is right at every size");
        if (view.contains("moves") && (view["moves"] != true || !view.contains("web"))) throw Refusal("view.moves is true, with web: true, or not there");
        bool pages = false, panels = false;
        for (const auto& p : m.ui["presentations"].toArray()) (p.toObject()["web"].toBool() ? pages : panels) = true;
        if (!view.contains("web")) {
            m.qml = string(view, "qml", "view.", "[A-Z][A-Za-z0-9]*(\\.[A-Z][A-Za-z0-9]*)*");
            if (!panels) throw Refusal("view: every presentation is a page: web: true in place of qml");
        } else {
            if (view["web"] != true) throw Refusal("view.web is true, or not there");
            m.ui["moves"] = view["moves"].toBool();
            if (view.contains("qml")) throw Refusal("view: qml or web, not both; one presentation may be a page by its own web: true");
        }
        if (pages) {
            if (!m.needs.contains(WebView)) throw Refusal(QString("view.web: needs does not name ") + WebView);
            const auto there = [&](const QString& file) {
                if (QFileInfo(dir.filePath() + "/web/" + file).canonicalFilePath() != dir.canonicalFilePath() + "/web/" + file)
                    throw Refusal("view.web: no web/" + file);
            };
            for (const auto& value : m.ui["presentations"].toArray()) {
                const auto p = value.toObject();
                if (!p["web"].toBool()) continue;
                there(p["page"].toString("index.html").section('?', 0, 0));
                if (p.contains("before")) there(p["before"].toString());
            }
            m.web = dir.canonicalFilePath() + "/web";
        }

        // A plugin with a view is a node (PluginNodes.h): its view is a library of its node, its operations are typed messages.
        if (!m.id) throw Refusal("view: id is missing: a plugin with a view is a node, at its address");
        if (view.contains("ui")) throw Refusal("view.ui: a node has no routes");

        const auto library = string(view, "library", "view.", "[A-Za-z0-9_-][A-Za-z0-9._-]*");
        const QString built = machine.isEmpty() ? QString(Machine) : machine;
        // Each version's at a place of its own (ivx-docs, IVX-HMI-LIVE §4): a library that stays in the process never stands for the next.
        static const QRegularExpression aVersion("\\A[A-Za-z0-9][A-Za-z0-9.+_-]*\\z");
        if (!aVersion.match(m.version).hasMatch()) throw Refusal("version: a plugin with a view has one, of letters, digits and . + _ -");
        const QFileInfo file(dir.filePath() + "/view/" + built + "/" + m.version + "/" + library);
        if (!file.isFile()) throw Refusal(QString("view.library: no view/%1/%2/%3").arg(built, m.version, library));
        m.library = file.canonicalFilePath();
        if (!m.library.startsWith(dir.canonicalFilePath() + "/")) throw Refusal("view.library is outside the plugin");
        out.outcome = PluginRead::Loaded;
    } catch (const Refusal& refusal) {
        out.reason = refusal.what();
    }
    return out;
}

Platform readPlatform(const QString& servicesDir, const QStringList& facilities) {
    Platform out;
    out.facilities = facilities;
    for (const auto& file : QDir(servicesDir).entryInfoList({"*.yaml"}, QDir::Files, QDir::Name)) {
        try {
            const auto s = object(mapping(file.filePath()), "service", {"name", "unit", "user", "socket", "audio"});
            const auto name = string(s, "name", "", Name);
            if (name != file.completeBaseName()) throw Refusal("name " + name + " is not the file's");
            if (s.contains("unit") == s.contains("user")) throw Refusal("service: unit or user, one of them");
            const auto unit = s.contains("user") ? "user:" + string(s, "user", "", "[a-z][a-z0-9-]*(\\.[a-z][a-z0-9-]*)?") : string(s, "unit", "", "[A-Za-z0-9@._-]+\\.service");
            // These say nothing of who it is: all that Theia itself runs is theirs.
            if (unit == "user:root" || unit == "user:theia" || unit == "theia-supervisor.service") throw Refusal("service: " + unit + " is not one service's own");
            const auto plays = roles(s, "");
            // A plugin reaches a system part by its socket, or, a node, by the audio service's node port, where the part is
            // known by its unit: then it has none (unmet() lets only a node ask for it). Nina's voice and our pages have none.
            const auto socket = s.contains("socket") ? string(s, "socket", "", "(unix:///|tcp://)[^\\s]+") : QString();
            out.services[name] = {unit, socket, plays};
        } catch (const Refusal& refusal) {
            out.refused.append(file.fileName() + ": " + refusal.what());
        }
    }
    return out;
}

QStringList readSwitchedOff(const QString& path) {
    static const QRegularExpression name(QStringLiteral("\\A(?:%1)\\z").arg(Name));
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(file.read(1 << 16)).split('\n').filter(name);
}

Device readDevice(const QString& file, bool ofAnyMachine) {
    Device out;
    try {
        const auto root = object(mapping(file), "platform", {"build", "machine", "qt", "facilities", "plugins"});
        Device d;
        d.build = string(root, "build", "", "[A-Za-z0-9._-]+");
        d.machine = string(root, "machine", "", "x86_64|aarch64");
        if (!ofAnyMachine && d.machine != Machine) throw Refusal("machine " + d.machine + " is not this one's, " + Machine);
        d.qt = string(root, "qt", "", "[0-9]+\\.[0-9]+\\.[0-9]+");
        d.facilities = strings(root["facilities"], "facilities", "[a-z][a-z0-9-]*/[0-9]+");
        if (root.contains("plugins")) {
            const auto plugins = object(root["plugins"], "plugins", {"install", "listing"});
            if (!plugins["install"].isBool()) throw Refusal("plugins.install must be true or false");
            d.install = plugins["install"].toBool();
            if (plugins.contains("listing")) {
                const auto listing = object(plugins["listing"], "plugins.listing", {"repo", "commit"});
                d.repo = string(listing, "repo", "plugins.listing.", "[A-Za-z0-9-]+/[A-Za-z0-9._-]+");
                d.commit = string(listing, "commit", "plugins.listing.", "[0-9a-f]{40}");
            }
        }
        return d;
    } catch (const Refusal& refusal) {
        out.problem = refusal.what();
    }
    return out;
}

QStringList pluginRoots(const QString& image, const QString& installed, const Device& device) {
    return device.install ? QStringList{image, installed} : QStringList{image};
}

QList<PluginDir> pluginDirs(const QStringList& roots) {
    QList<PluginDir> out;
    QSet<QString> earlier;
    for (const auto& root : roots) {
        QStringList names;  // a name with a leading dot is hidden: the installer's
        for (const auto& dir : QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            out.append({dir.filePath(), dir.fileName(), earlier.contains(dir.fileName())});
            names.append(dir.fileName());
        }
        earlier.unite(QSet<QString>(names.begin(), names.end()));
    }
    return out;
}

QString viewFolder(const PluginManifest& plugin) {
    return "/qt/qml/" + QString(plugin.qml).replace('.', '/') + "/" + plugin.version;
}

ViewForm viewForm(const QString& folder, const QString& module) {
    // Its pages are loaded by their address, which has the version: Qt finds none of them by the module's name.
    const QRegularExpression itself("^\\s*import\\s+" + QRegularExpression::escape(module) + "(\\s|;|$)", QRegularExpression::MultilineOption);
    if (!module.isEmpty())
        for (const auto& name : QDir(folder).entryList({"*.qml"}, QDir::Files))
            if (QFile file(folder + "/" + name); file.open(QIODevice::ReadOnly) && itself.match(QString::fromUtf8(file.readAll())).hasMatch())
                return {false, name + " imports its own module " + module + ": what lies beside it is there without an import"};
    const auto has = [&](const char* name) { return QFile::exists(folder + "/" + name); };
    const bool faces = has("Simple.qml"), one = has("Panel.qml") || has("Pane.qml");
    if (faces && one)
        return {false, "its module has Simple.qml and Panel.qml or Pane.qml: Simple.qml and Full.qml are the names of its two faces, so a part of another view is called otherwise"};
    if (faces != has("Full.qml") && !one)
        return {false, "of its two faces Simple.qml and Full.qml one is not there"};
    return {faces, {}};
}

QString unmet(const PluginManifest& plugin, const Platform& platform) {
    for (const auto& need : plugin.needs)
        if (!platform.facilities.contains(need)) return "needs " + need + ", which this device does not offer";
    for (const auto& [name, roles] : plugin.services) {
        if (roles.contains(Assistant)) return "system part " + name + ": audio role Assistant is Nina's alone";
        const auto s = platform.services.find(name);
        if (s == platform.services.end()) return "system part " + name + " is not on this device";
        if (s->second.socket.isEmpty() && s->second.unit != Pages && !plugin.id)
            return "system part " + name + " has no socket: only a plugin that is a node asks for it, by the audio service's node port";
        auto asked = roles, has = s->second.roles;  // the same roles, in any order
        asked.sort();
        has.sort();
        if (asked != has)
            return QString("system part %1: audio role %2 asked, the platform has %3").arg(name, named(roles), named(s->second.roles));
    }
    return {};
}

}  // namespace ivx
