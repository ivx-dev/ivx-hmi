// The rules of plugin.yaml and of the platform's table (IVX-HMI §19). Each bad
// manifest differs from the good one in one place, and must be refused for it.
#include "Plugin.h"
#include "Yaml.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <cstdio>

#define CHECK(condition) do { if (!(condition)) { \
    qCritical() << "Failed at" << __LINE__ << #condition; return 1; \
} } while (false)

using ivx::PluginRead;

static QString root;

static void write(const QString& path, const QByteArray& text) {
    QDir().mkpath(QFileInfo(path).path());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(text) != text.size()) qFatal("cannot write");
}

static const QByteArray good = R"(# a comment
name: test-radio
id: 7
kind: full
category: skills/media
targets: [host, ivx]
version: 0.1.0
line: "a radio: for tests"
needs: [ivx-view/1]
brings: []
hosts: [api.example.org, 1a.example.org, "*.example.org"]
view:
  title: Test radio
  library: libtest-view.so
  qml: TestRadio.View
  icon: radio
  order: 31
  launcher: true
  presentations:
    - {id: full, kind: full}
    - {id: card, kind: card}
system:
  folders: [run, state]
  memory_mb: 48
  address_families: [netlink]
  units:
    ivx-test-radio-obex.service:
      address_families: [bluetooth]
  services:
    - {name: mpd, version: 0.24, provided_by: image, audio: {role: Music}}
settings:
  - {key: step, label: "Count by", unit: km, note: "At each press."}
  - {key: loud, label: Loud}
)";

static PluginRead read(const QByteArray& manifest) {
    write(root + "/test-radio/plugin.yaml", manifest);
    return ivx::readPlugin(root + "/test-radio");
}

int main() {
    root = qEnvironmentVariable("TEST_TMPDIR") + "/plugins";
    for (const auto* machine : {"x86_64", "aarch64"})
        write(root + "/test-radio/view/" + machine + "/0.1.0/libtest-view.so", "");

    const auto ok = read(good);
    if (!ok.reason.isEmpty()) qCritical() << ok.reason;
    CHECK(ok.outcome == PluginRead::Loaded);
    const auto& m = ok.manifest;
    CHECK(m.name == "test-radio" && m.id == 7 && m.qml == "TestRadio.View");
    CHECK(m.library.startsWith(root) && m.library.endsWith("/libtest-view.so"));
    CHECK(m.needs == QStringList{"ivx-view/1"});
    CHECK(m.services.size() == 1 && m.services.at("mpd") == QStringList{"Music"} && m.folders == QStringList({"run", "state"}));
    CHECK(m.memoryMb == 48 && m.hosts.size() == 3 && m.settings.size() == 2 && m.settings[0].toObject()["unit"] == "km" && m.settings[0].toObject()["note"] == "At each press." && m.settings[1].toObject()["note"] == "" && m.settings[1].toObject()["label"] == "Loud");
    CHECK(m.ui["name"] == "Test radio" && m.ui["order"] == 31 && m.ui["launcher"] == true);
    const auto card = m.ui["presentations"].toArray()[1].toObject();
    CHECK(card["id"] == "test-radio.card");
    const auto look = read(QByteArray(good).replace("kind: card", "kind: card, size: half").replace("  icon: radio", "  icon: radio\n  scene: music\n  focus: 92% 100%")).manifest.ui;
    CHECK(look["scene"] == "music" && look["focus"] == "92% 100%" && look["presentations"].toArray()[1].toObject()["size"] == "half");
    CHECK(!m.ui.contains("scene") && !card.contains("size"));
    std::puts("PASS a good manifest, with Nina's own keys left alone");

    struct Case { const char *from, *to, *why; };
    const Case refused[] = {
        {"kind: full\n", "kind: full\nkind: full\n", "duplicate key kind"},
        {"targets: [host, ivx]", "targets: &t [host, ivx]", "anchor"},
        {"brings: []", "brings: *t", "alias"},
        {"version: 0.1.0", "version: !!str 0.1.0", "tag"},
        {"# a comment\n", "--- \na: 1\n---\n", "a second document"},
        {"name: test-radio", "name: other", "not the directory's"},
        {"name: test-radio", "name: Test_Radio", "name is not valid"},
        {"name: test-radio\n", "", "name is missing"},
        {"targets: [host, ivx]", "targets: ivx", "targets must be a list"},
        {"needs: [ivx-view/1]", "needs: [ivx-view]", "needs: not valid: ivx-view"},
        {"  title: Test radio\n", "", "view.title is missing"},
        {"  title: Test radio\n", "  title: Test radio\n  colour: red\n", "unknown key view.colour"},
        {"  title: Test radio\n", "  title: Test radio\n  look: free\n", "view.look is own"},
        {"  title: Test radio\n", "  title: Test radio\n  one_face: true\n", "view.one_face says why"},
        {"  icon: radio", "  icon: ../radio", "view.icon"},
        {"note: \"At each press.\"", "note: \"\"", "settings[].note is not valid"},
        {"  order: 31", "  order: 31.5", "view.order"},
        {"  order: 31", "  order: \"31\"", "view.order"},
        {"  launcher: true", "  launcher: yes", "view.launcher"},
        {"  launcher: true", "  launcher: true\n  restart: false", "view.restart is true, or not there"},
        {"  launcher: true", "  launcher: true\n  moves: true", "view.moves is true, with web: true"},
        {"    - {id: full, kind: full}\n", "", "view.launcher needs a full"},
        {"{id: full, kind: full}", "{id: full, kind: full, size: half}", "only a card has a size"},
        {"id: card, kind: card", "id: card, head: false, kind: card", "head is true or false, of a full one"},
        {"id: full, kind: full", "id: full, edge: true, kind: full", "edge is true, with head: false"},
        {"kind: card", "kind: pane", "folded is said of a pane"},
        {"kind: card", "kind: card, folded: stays", "folded is said of a pane"},
        {"kind: card", "kind: pane, folded: goes", "folded is not valid"},
        {"kind: card", "kind: card, parked: true", "parked is true, of a pane"},
        {"kind: card", "kind: pane, folded: stays, parked: false", "parked is true, of a pane"},
        {"kind: card", "kind: card, priority: 1", "priority is 1 or 2, of a pane"},
        {"kind: card", "kind: pane, folded: stays, priority: 3", "priority is 1 or 2, of a pane"},
        {"kind: card", "kind: pane, folded: stays, priority: first", "priority is 1 or 2, of a pane"},
        {"kind: card", "kind: card, on_full: fold", "on_full is fold, of a pane"},
        {"kind: card", "kind: pane, folded: stays, on_full: stay", "on_full is fold, of a pane"},
        {"kind: card", "kind: pane, folded: returns, on_full: fold", "on_full is fold, of a pane"},
        {"kind: card", "kind: pane, folded: stays, parked: true, on_full: fold", "on_full is fold, of a pane"},
        {"kind: card", "kind: card, reach: full", "reach is full, of a pane"},
        {"kind: card", "kind: pane, folded: stays, reach: left", "reach is full, of a pane"},
        {"kind: card", "kind: pane, folded: returns, reach: full", "reach is full, of a pane"},
        {"id: card, kind: card", "id: full, kind: card", "twice: full"},
        {"id: card, kind: card", "id: other, kind: full", "more than one full"},
        {"kind: card", "kind: card, page: live/side.html", "page is of a settings one"},
        {"kind: card", "kind: settings, page: live/side.html", "page is of a settings one"},
        {"kind: card", "kind: card, before: car.js", "before is of one with a page"},
        {"kind: card", "kind: card, region: media", "unknown key view.presentations[].region"},
        {"kind: card", "kind: card, size: small", "size is not valid"},
        {"kind: card", "kind: card, compact: 1", "compact must be"},
        {"  title: Test radio\n", "  title: Thirteen long\n", "view.title is not valid"},
        {"  icon: radio", "  icon: radio\n  scene: ../music", "view.scene is not valid"},
        {"  icon: radio", "  icon: radio\n  scene: music\n  focus: 101% 5%", "view.focus is not valid"},
        {"  icon: radio", "  icon: radio\n  focus: 92% 55%", "view.focus needs a scene"},
        {"library: libtest-view.so", "library: ../x86_64/libtest-view.so", "view.library is not valid"},
        {"library: libtest-view.so", "library: libnone.so", "/libnone.so"},
        {"qml: TestRadio.View", "qml: ../../Main", "view.qml"},
        // The old form, a module served by a plugin host on a socket, is gone: a view is a node's, and a node has no routes.
        {"id: 7\n", "id: 7\nmodule:\n  wasm: radio.wasm\n  routes: [/ui/state]\n", "module: that form is gone; a plugin with a process is a node of Theia's, by its id"},
        {"  order: 31\n", "  order: 31\n  ui: [/ui/play]\n", "view.ui: a node has no routes"},
        {"id: 7\n", "", "view: id is missing: a plugin with a view is a node"},
        {"provided_by: image", "provided_by: plugin", "provided_by"},
        {"provided_by: image", "provided_by: image, unit: mpd.service", "unknown key system.services[].unit"},
        {"system:\n", "system:\n  packages: [mpd]\n", "unknown key system.packages"},
        {"[run, state]", "[run, /etc]", "system.folders: not valid: /etc"},
        {"[run, state]", "[run, run]", "system.folders: twice: run"},
        {"[run, state]", "[run]", "settings are kept in the folder state"},
        {"memory_mb: 48", "memory_mb: 2000", "system.memory_mb"},
        {"[netlink]", "[packet]", "system.address_families: not valid: packet"},
        {"[netlink]", "[netlink, can]", "system.address_families: not valid: can"},
        {"[netlink]", "[netlink, netlink]", "system.address_families: twice: netlink"},
        {"[netlink]", "netlink", "system.address_families must be a list"},
        {"[bluetooth]", "[packet]", "system.units.ivx-test-radio-obex.service.address_families: not valid: packet"},
        {"[bluetooth]", "[]", "system.units.ivx-test-radio-obex.service.address_families names no family"},
        {"    ivx-test-radio-obex.service:", "    obex:", "system.units: not a unit's name: obex"},
        {"    ivx-test-radio-obex.service:", "    ivx-phone-obex.service:", "system.units: ivx-phone-obex.service is not a unit of test-radio's own"},
        {"    ivx-test-radio-obex.service:", "    ivx-test-radiox.service:", "is not a unit of test-radio's own"},
        {"      address_families: [bluetooth]", "      families: [bluetooth]", "unknown key system.units.ivx-test-radio-obex.service.families"},
        {"  units:\n    ivx-test-radio-obex.service:\n      address_families: [bluetooth]\n", "  units: {}\n", "system.units must be a mapping of units"},
        {"api.example.org", "\"https://api.example.org\"", "hosts: not valid"},
        {"api.example.org", "10.0.0.1", "hosts: not valid"},
        {"api.example.org", "\"*.org\"", "hosts: not valid"},
        {"api.example.org", "\"*\"", "hosts: not valid"},
        {"api.example.org", "\"api.*.org\"", "hosts: not valid"},
        {"key: loud", "key: step", "settings: twice: step"},
        {", label: Loud", "", "settings[].label is missing"},
        {"label: Loud", "label: Loud, default: true", "unknown key settings[].default"},
        {"{role: Music}", "{role: Music, volume: 1}", "unknown key system.services[].audio.volume"},
        {"{role: Music}", "{role: 7}", "role is not valid"},
        {"{role: Music}", "{role: Music, roles: [Call]}", "role or roles, one of the two"},
        {"{role: Music}", "{roles: []}", "audio.roles is empty"},
        {"{role: Music}", "{roles: [Call, Call]}", "twice: Call"},
        {"{role: Music}", "{roles: [Call, Assistant]}", "Assistant is a part of its own"},
        {"view:\n", "view: [\n", "line"},
        // A plugin's views in the top bar (IVX-HMI-BAR), and a page that is another's view.
        {"  launcher: true", "  launcher: true\n  views: []", "view.views is empty"},
        {"  launcher: true", "  launcher: true\n  views: {id: a}", "view.views must be a list"},
        {"  launcher: true", "  launcher: true\n  views: [a]", "view.views[] must be a mapping"},
        {"  launcher: true", "  launcher: true\n  views: [{id: a, name: A}]", "view.views[].icon is missing"},
        {"  launcher: true", "  launcher: true\n  views: [{id: a, name: A, icon: a, page: x.html}]", "unknown key view.views[].page"},
        {"  launcher: true", "  launcher: true\n  views: [{id: A, name: A, icon: a}]", "view.views[].id is not valid"},
        {"  launcher: true", "  launcher: true\n  views: [{id: a, name: Thirteen long, icon: a}]", "view.views[].name is not valid"},
        {"  launcher: true", "  launcher: true\n  views: [{id: a, name: A, icon: ../a}]", "view.views[].icon is not valid"},
        {"  launcher: true", "  launcher: true\n  views: [{id: a, name: A, icon: a}, {id: a, name: B, icon: b}]", "view.menu: twice: a"},
        {"  launcher: true", "  launcher: false\n  views: [{id: a, name: A, icon: a}]", "view.menu is of a plugin with a launcher"},
        {"  launcher: true", "  launcher: true\n  views: [{id: a, name: A, icon: a}]\n  default_view: b", "view.default_view is not one of view.views"},
        {"  launcher: true", "  launcher: true\n  default_view: a", "view.default_view is not one of view.views"},
        {"  launcher: true", "  launcher: true\n  views: [{id: a, name: A, icon: a}]\n  default_view: [a]", "view.default_view is not valid"},
        {"  launcher: true", "  launcher: true\n  view_of: {plugin: agenda, id: t, name: T, icon: timer}", "view.view_of is of a plugin with launcher: false"},
        {"  launcher: true", "  launcher: false\n  view_of: {plugin: test-radio, id: t, name: T, icon: timer}", "view.view_of names another plugin"},
        {"  launcher: true", "  launcher: false\n  view_of: {plugin: agenda, id: t, name: T, icon: timer, order: 2}", "unknown key view.view_of.order"},
        {"  launcher: true", "  launcher: false\n  view_of: agenda", "view.view_of must be a mapping"},
        {"  launcher: true", "  launcher: false\n  view_of: {plugin: Agenda, id: t, name: T, icon: timer}", "view.view_of.plugin is not valid"},
        {"  launcher: true", "  launcher: false\n  view_of: {plugin: agenda, id: t t, name: T, icon: timer}", "view.view_of.id is not valid"},
        // Its menu as a tree (IVX-HMI-VIEW §3).
        {"  launcher: true", "  launcher: true\n  menu: {card: false}", "view.menu: the plugin has no page and none below it"},
        {"  launcher: true", "  launcher: true\n  menu: {items: []}", "view.menu.items is empty"},
        {"  launcher: true", "  launcher: true\n  menu: {items: [{id: a, name: Thirteen long}]}", "view.menu.items[].name is not valid"},
        {"  launcher: true", "  launcher: true\n  menu: {items: [{id: a, name: A, items: [{id: B, name: B}]}]}", "view.menu.items[].items[].id is not valid"},
        {"  launcher: true", "  launcher: true\n  menu: {card: yes, items: [{id: a, name: A}]}", "view.menu.card must be true or false"},
        {"  launcher: true", "  launcher: true\n  menu: {items: [{id: a, name: A, page: b}]}", "unknown key view.menu.items[].page"},
        {"  launcher: true", "  launcher: true\n  menu: {items: [{id: a, name: A, items: [{id: a, name: B}]}]}", "view.menu: twice: a"},
        {"  launcher: true", "  launcher: true\n  menu: {items: [{id: a, name: A, items: [{id: b, name: B, items: [{id: c, name: C, items: [{id: d, name: D}]}]}]}]}",
         "view.menu: more than three levels below the plugin"},
        {"  launcher: true", "  launcher: true\n  menu: {items: [{id: a, name: A}, {id: b, name: A}, {id: c, name: A}, {id: d, name: A}, {id: e, name: A}, "
                             "{id: f, name: A}, {id: g, name: A}, {id: h, name: A}, {id: i, name: A}]}", "view.menu.items: more than 8"},
        {"  launcher: true", "  launcher: true\n  menu: {items: [{id: a, name: A, card: false}]}", "view.menu: a has no page and none below it"},
        {"  launcher: true", "  launcher: true\n  menu: {card: false, items: [{id: a, name: A, card: false, items: [{id: b, name: B, card: false}]}]}",
         "view.menu: the plugin has no page and none below it"},
        {"  launcher: true", "  launcher: true\n  menu: {items: [{id: a, name: A}]}\n  views: [{id: b, name: B, icon: b}]", "view.menu, or views and default_view of before, not both"},
        {"  launcher: true", "  launcher: false\n  menu: {items: [{id: a, name: A}]}", "view.menu is of a plugin with a launcher"},
        {"  launcher: true", "  launcher: true\n  configure: a", "view.configure needs view.menu"},
        {"  launcher: true", "  launcher: false\n  configure: a", "view.configure needs view.menu"},
        {"  launcher: true", "  launcher: false\n  views: [{id: a, name: A, icon: a}]\n  configure: b", "view.configure needs view.menu"},
        {"  launcher: true", "  launcher: false\n  menu: {items: [{id: a, name: A}]}\n  configure: b", "view.configure is not a node of view.menu"},
        {"  launcher: true", "  launcher: false\n  menu: {items: [{id: a, name: A}]}\n  configure: a\n  menu_of: {plugin: agenda, id: t, name: T}", "view.menu is of a plugin with a launcher"},
        {"  launcher: true", "  launcher: true\n  menu: {items: [{id: a, name: A}]}\n  configure: b", "view.configure is not a node of view.menu"},
        {"  launcher: true", "  launcher: true\n  menu: {items: [{id: a, name: A}]}\n  configure: [a]", "view.configure is not valid"},
        {"  launcher: true", "  launcher: false\n  menu_of: {plugin: agenda, under: Calendar, id: t, name: T}", "view.menu_of.under is not valid"},
        {"  launcher: true", "  launcher: false\n  menu_of: {plugin: agenda, id: t, name: T}\n  view_of: {plugin: agenda, id: t, name: T}", "view.menu_of, or view_of of before, not both"},
        {"  launcher: true", "  launcher: true\n  menu_of: {plugin: agenda, id: t, name: T}", "view.menu_of is of a plugin with launcher: false"},
    };
    for (const auto& c : refused) {
        if (good.count(c.from) != 1) { qCritical() << "bad case" << c.from; return 1; }
        const auto got = read(QByteArray(good).replace(c.from, c.to));
        if (got.outcome != PluginRead::Refused || !got.reason.contains(c.why)) {
            qCritical() << "Failed at" << __LINE__ << c.to << "->" << got.outcome << got.reason;
            return 1;
        }
    }
    CHECK(read(good + QByteArray(66000, '#')).reason.contains("64 KiB"));
    CHECK(read(good + "deep: " + QByteArray(40, '[') + QByteArray(40, ']') + "\n").reason.contains("deeply"));
    CHECK(read("name: \xff\n").outcome == PluginRead::Refused && read("").reason.contains("empty"));
    CHECK(read("- a\n").reason.contains("must be a mapping"));
    CHECK(ivx::readPlugin(root + "/nothing").reason.contains("cannot read"));
    std::printf("PASS %zu broken manifests and 6 broken files, each refused for its own reason\n", std::size(refused));

    // The settings' page has a menu, at the top bar's Settings, and no launcher.
    const auto groups = read(QByteArray(good).replace("  launcher: true", "  launcher: false\n  menu: {card: false, items: [{id: a, name: A}, {id: b, name: B}]}").replace("kind: full", "kind: settings"));
    if (groups.outcome != PluginRead::Loaded) qCritical() << groups.reason;
    CHECK(groups.outcome == PluginRead::Loaded && groups.manifest.ui["launcher"] == false && groups.manifest.ui["menu"].toObject()["items"].toArray().size() == 2);
    // A plugin without a button in the bar whose menu is opened from its settings.
    const auto configured = read(QByteArray(good).replace("  launcher: true", "  launcher: false\n  menu: {items: [{id: a, name: A}]}\n  configure: a"));
    if (configured.outcome != PluginRead::Loaded) qCritical() << configured.reason;
    CHECK(configured.outcome == PluginRead::Loaded && configured.manifest.ui["launcher"] == false && configured.manifest.ui["configure"] == "a");
    // The menu (IVX-HMI-VIEW §3): a tree given on as written, each node's card said; views and default_view of before read as a tree
    // of one level, the default view first and the root without a page; view_of as a menu_of under the root.
    const auto tree = read(QByteArray(good).replace("  launcher: true", "  launcher: true\n  menu:\n    card: false\n    items:\n"
                                                                        "      - {id: seats, name: Seats, items: [{id: driver, name: Driver}]}\n"
                                                                        "      - {id: doors, name: Doors, icon: doors, card: false, items: [{id: front, name: Front}]}"));
    CHECK(tree.outcome == PluginRead::Loaded && !m.ui.contains("menu"));
    CHECK(tree.manifest.ui["menu"] == QJsonObject({{"card", false}, {"items", QJsonArray({
        QJsonObject{{"id", "seats"}, {"name", "Seats"}, {"card", true}, {"items", QJsonArray({QJsonObject{{"id", "driver"}, {"name", "Driver"}, {"card", true}}})}},
        QJsonObject{{"id", "doors"}, {"name", "Doors"}, {"icon", "doors"}, {"card", false}, {"items", QJsonArray({QJsonObject{{"id", "front"}, {"name", "Front"}, {"card", true}}})}}})}}));
    const auto views = read(QByteArray(good).replace("  launcher: true", "  launcher: true\n  views:\n    - {id: seats, name: Seats, icon: seats}\n"
                                                                         "    - {id: doors, name: Doors, icon: doors}\n  default_view: doors"));
    CHECK(views.outcome == PluginRead::Loaded && !views.manifest.ui.contains("views") && !views.manifest.ui.contains("default_view"));
    CHECK(views.manifest.ui["menu"] == QJsonObject({{"card", false}, {"items", QJsonArray({
        QJsonObject{{"id", "doors"}, {"name", "Doors"}, {"icon", "doors"}, {"card", true}}, QJsonObject{{"id", "seats"}, {"name", "Seats"}, {"icon", "seats"}, {"card", true}}})}}));
    CHECK(read(QByteArray(good).replace("  launcher: true", "  launcher: true\n  views: [{id: a, name: A, icon: a}]")).manifest.ui["menu"].toObject()["card"] == true);
    const auto guest = read(QByteArray(good).replace("  launcher: true", "  launcher: false\n  view_of: {plugin: agenda, id: timers, name: Timers, icon: timer}"));
    CHECK(guest.outcome == PluginRead::Loaded && guest.manifest.ui["launcher"] == false && !m.ui.contains("menu_of") && !guest.manifest.ui.contains("view_of"));
    CHECK(guest.manifest.ui["menu_of"] == QJsonObject({{"plugin", "agenda"}, {"under", ""}, {"id", "timers"}, {"name", "Timers"}, {"icon", "timer"}}));
    const auto under = read(QByteArray(good).replace("  launcher: true", "  launcher: false\n  menu_of: {plugin: agenda, under: calendar/day, id: timers, name: Timers}"));
    CHECK(under.outcome == PluginRead::Loaded && under.manifest.ui["menu_of"] == QJsonObject({{"plugin", "agenda"}, {"under", "calendar/day"}, {"id", "timers"}, {"name", "Timers"}}));
    const auto noFull = read(QByteArray(good).replace("  launcher: true", "  launcher: false\n  view_of: {plugin: agenda, id: timers, name: Timers, icon: timer}")
                                 .replace("    - {id: full, kind: full}\n", ""));
    CHECK(noFull.outcome == PluginRead::Refused && noFull.reason == "view.view_of needs a full presentation");
    std::puts("PASS menu, menu_of, and views, default_view and view_of of before: given on as one tree; each broken one refused for its own reason");

    // A plugin with a view is a node, whose operations are typed messages.
    const QByteArray node = QByteArray(good).replace("[ivx-view/1]", "[ivx-view/2]");
    const auto asNode = read(node);
    CHECK(asNode.outcome == PluginRead::Loaded && asNode.manifest.id == 7);
    // Its node is in Nina's process: it has none, and nothing that is a process's.
    const auto hers = [&](const QByteArray& more, const QByteArray& of = "id: 7\n") {
        QByteArray text = QByteArray(node).replace("id: 7\n", of + more);
        return read(text.replace("hosts: [api.example.org, 1a.example.org, \"*.example.org\"]\n", "").left(text.indexOf("system:")));
    };
    CHECK(!asNode.manifest.served && hers("served_by: nina\n").outcome == PluginRead::Loaded && hers("served_by: nina\n").manifest.served);
    CHECK(hers("served_by: radio\n").reason.contains("served_by") && hers("served_by: nina\n", "").reason.contains("id is missing"));
    CHECK(hers("served_by: nina\nhosts: [a.example]\n").reason.contains("no process, and so no hosts"));
    CHECK(read(QByteArray(node).replace("id: 7\n", "id: 7\nserved_by: nina\n")).reason.contains("so no system"));
    // Its node is IVI Core's own: files for Nina, and no view.
    const auto own = read("name: test-radio\nid: 7\nversion: 0.1.0\ntargets: [ivx]\nserved_by: ivi-core\n");
    CHECK(own.outcome == PluginRead::Skipped && own.manifest.own && !own.manifest.served && own.manifest.version == "0.1.0" && own.reason.contains("IVI Core's own"));
    CHECK(hers("served_by: ivi-core\n").reason.contains("without a view") && !hers("served_by: nina\n").manifest.own);
    CHECK(read(QByteArray(node).replace("  order: 31\n", "  order: 31\n  ui: []\n")).reason.contains("a node has no routes"));
    for (const char* id : {"0", "65536", "1.5", "one"})
        CHECK(read(QByteArray(node).replace("id: 7", QByteArray("id: ") + id)).reason.contains("1 to 65535"));
    std::puts("PASS a plugin with a view is a node: an id, no routes");

    // Not for this device's target: skipped, whatever its IVX sections say.
    CHECK(read(QByteArray(good).replace("[host, ivx]", "[host]").replace("order: 31", "colour: 1")).outcome == PluginRead::Skipped);
    CHECK(read(good.left(good.indexOf("view:"))).reason == "no view");
    // A persona: files for Nina, and nothing that runs or shows.
    const auto persona = [&](const QByteArray& text) {
        write(root + "/persona-elio/plugin.yaml", text);
        return ivx::readPlugin(root + "/persona-elio");
    };
    const QByteArray elio = "name: persona-elio\nid: 7\nkind: persona\nversion: 0.2.2\ntargets: [ivx]\nneeds: []\nprovides: {persona: elio}\n";
    const auto its = persona(elio);
    CHECK(its.outcome == PluginRead::Skipped && its.reason == "a persona: Nina reads it" && its.manifest.persona == "elio" &&
          its.manifest.id == 7 && its.manifest.version == "0.2.2" && read(good).manifest.persona.isEmpty());
    CHECK(persona(elio + "module: {wasm: x.wasm}\n").reason.contains("module: that form is gone"));
    for (const char* part : {"view: {title: x}", "system: {memory_mb: 8}", "process: x", "hosts: [a.example]",
                             "settings: [{key: a, label: A}]", "skill: {composition: x}"}) {
        const auto refused = persona(elio + part + "\n");
        CHECK(refused.outcome == PluginRead::Refused && refused.reason == "a persona has files only, and no " + QString(part).section(':', 0, 0));
    }
    CHECK(persona(QByteArray(elio).replace("{persona: elio}", "{persona: silas}")).reason.contains("provides.persona"));
    CHECK(persona(QByteArray(elio).replace("provides: {persona: elio}\n", "")).outcome == PluginRead::Refused);
    CHECK(persona(QByteArray(elio).replace("id: 7\n", "")).reason == "id is missing");
    CHECK(QDir(root + "/persona-elio").removeRecursively());
    std::puts("PASS a persona: files for Nina, nothing that runs or shows");

    // Its small picture: there when it is as it should be, by the format's three kinds; else it has none, and is taken all the same.
    {
        const auto webp = [](const char* kind, std::initializer_list<int> rest, int more = 0) {
            QByteArray out = QByteArray("RIFF....WEBP") + kind + "....";
            for (int one : rest) out += char(one);
            return out + QByteArray(std::max(0, 30 - int(out.size())) + more, 'x');
        };
        const auto lossy = webp("VP8 ", {0, 0, 0, 0x9d, 1, 0x2a, 128, 0, 128, 0}), lossless = webp("VP8L", {0x2f, 0x7f, 0xc0, 0x1f, 0});
        const auto wide = webp("VP8X", {0, 0, 0, 0, 127, 0, 0, 127, 0, 0});
        const auto file = root + "/test-radio/avatar.webp";
        const QByteArray named = QByteArray(good) + "avatar: avatar.webp\n";
        const auto has = [&](const QByteArray& text, const QByteArray& picture) {
            write(file, picture);
            const auto got = read(text);
            if (got.outcome != PluginRead::Loaded || (!got.manifest.avatar.isEmpty() && QFileInfo(got.manifest.avatar) != QFileInfo(file))) return 2;
            return int(!got.manifest.avatar.isEmpty());
        };
        CHECK(has(named, lossy) == 1 && has(named, lossless) == 1 && has(named, wide) == 1);
        CHECK(has(good, lossy) == 0);
        CHECK(has(named, webp("VP8 ", {0, 0, 0, 0x9d, 1, 0x2a, 129, 0, 128, 0})) == 0 && has(named, webp("VP8L", {0x2f, 0x7f, 0xc0, 0x3f, 0})) == 0);
        CHECK(has(named, webp("VP8X", {2, 0, 0, 0, 127, 0, 0, 127, 0, 0})) == 0 && has(named, webp("VP8X", {0, 0, 0, 0, 127, 0, 0, 127, 1, 0})) == 0);  // it moves; too high
        CHECK(has(named, lossy + QByteArray(16 << 10, 'x')) == 0 && has(named, lossy.left(20)) == 0 && has(named, QByteArray(lossy).replace("RIFF", "GIF8")) == 0);
        write(root + "/../outside.webp", lossy);
        CHECK(QFile::remove(file) && QFile::link(root + "/../outside.webp", file) && read(named).manifest.avatar.isEmpty());
        CHECK(QFile::remove(file) && read(named).outcome == PluginRead::Loaded && read(named).manifest.avatar.isEmpty());
        write(root + "/persona-elio/avatar.webp", lossy);
        CHECK(!persona(elio + "avatar: avatar.webp\n").manifest.avatar.isEmpty() && QDir(root + "/persona-elio").removeRecursively());
    }
    std::puts("PASS a plugin's small picture, and none that is missing, larger, moving or a link");

    // A library reached through a link out of the plugin's directory.
    for (const auto* machine : {"x86_64", "aarch64"}) {
        write(root + "/../outside.so", "");
        QFile::link(root + "/../outside.so", root + "/test-radio/view/" + machine + "/0.1.0/liblink.so");
    }
    CHECK(read(QByteArray(good).replace("libtest-view.so", "liblink.so")).reason.contains("outside the plugin"));
    std::puts("PASS other targets and view-less plugins skipped, a library outside refused");

    // Scalars.
    QString error;
    const auto s = ivx::parseYaml("{a: yes, b: 0.1.0, c: 007, d: -2, e: 1.5, f: ~, g: 'true', h: true, i: 1e3}", &error);
    CHECK(s && (*s)["a"] == "yes" && (*s)["b"] == "0.1.0" && (*s)["c"] == 7 && (*s)["d"] == -2 && (*s)["e"] == 1.5);
    CHECK((*s)["f"].isNull() && (*s)["g"] == "true" && (*s)["h"] == true && (*s)["i"] == 1000);

    // The platform's table, and what it takes to run here.
    const auto table = root + "/../services.d/";
    write(table + "mpd.yaml", "name: mpd\nunit: mpd.service\nsocket: unix:///run/mpd/socket\naudio: {role: Music}\n");
    write(table + "quiet.yaml", "name: quiet\nunit: quiet.service\nsocket: unix:///run/quiet\n");
    write(table + "wrong.yaml", "name: mpd\nunit: x.service\nsocket: unix:///x\n");
    write(table + "extra.yaml", "name: extra\nunit: x.service\nsocket: unix:///x\ngroup: root\n");
    write(table + "nina.yaml", "name: nina\nunit: nina-car-core.service\naudio: {role: Assistant}\n");
    write(table + "page.yaml", "name: page\nunit: ivx-system-ui.service\naudio: {role: Music}\n");
    write(table + "nosocket.yaml", "name: nosocket\nunit: x.service\naudio: {role: Music}\n");
    write(table + "nounit.yaml", "name: nounit\nunit: /bin/sh\nsocket: unix:///x\n");
    auto platform = ivx::readPlatform(table, {"ivx-view/1"});
    CHECK(platform.services.size() == 5 && platform.services["page"].roles == QStringList{"Music"} && platform.services["page"].socket.isEmpty() && platform.services["nina"].roles == QStringList{"Assistant"} && platform.services["mpd"].unit == "mpd.service" &&
          platform.services["mpd"].socket == "unix:///run/mpd/socket" && platform.services["mpd"].roles == QStringList{"Music"});
    CHECK(platform.refused.size() == 3 && !platform.refused.join(' ').contains("nosocket"));
    // A child of Theia's supervisor is known by its user: one of its own, in place of a unit.
    const auto users = root + "/../users.d/";
    write(users + "nina.yaml", "name: nina\nuser: nina\naudio: {role: Assistant}\n");
    write(users + "bridge.yaml", "name: bridge\nuser: ivx-bridge.sound\nsocket: unix:///x\n");
    write(users + "both.yaml", "name: both\nuser: both\nunit: both.service\nsocket: unix:///x\n");
    write(users + "none.yaml", "name: none\nsocket: unix:///x\n");
    write(users + "root.yaml", "name: root\nuser: root\nsocket: unix:///x\n");
    write(users + "theia.yaml", "name: theia\nuser: theia\nsocket: unix:///x\n");
    write(users + "tree.yaml", "name: tree\nunit: theia-supervisor.service\nsocket: unix:///x\n");
    auto byUser = ivx::readPlatform(users, {});
    CHECK(byUser.services.size() == 2 && byUser.services["bridge"].unit == "user:ivx-bridge.sound" && byUser.services["nina"].unit == "user:nina" && byUser.refused.size() == 5);
    CHECK(byUser.refused.join(' ').count("one of them") == 2 && byUser.refused.join(' ').count("not one service's own") == 3);

    // A part without a socket: a node plugin asks for it by the audio service's node port, known by its unit; no other may.
    CHECK(platform.services["nosocket"].socket.isEmpty() && platform.services["nosocket"].unit == "x.service");
    auto asker = m;  // test-radio is a node: it has an id
    asker.services = {{"nosocket", {"Music"}}};
    CHECK(asker.id && ivx::unmet(asker, platform).isEmpty());
    asker.id = 0;
    CHECK(ivx::unmet(asker, platform).contains("system part nosocket has no socket: only a plugin that is a node asks for it"));
    asker.services = {{"page", {"Music"}}};  // what a plugin's page plays: our own process's, asked by any plugin
    CHECK(ivx::unmet(asker, platform).isEmpty());
    CHECK(platform.refused.join(' ').contains("service.group") && platform.refused.join(' ').contains("not the file's") &&
          platform.refused.join(' ').contains("unit is not valid"));
    CHECK(ivx::unmet(m, platform).isEmpty());
    auto without = platform;
    without.facilities = {"ivx-view/2"};
    CHECK(ivx::unmet(m, without).contains("ivx-view/1"));
    without = platform;
    without.services.erase("mpd");
    CHECK(ivx::unmet(m, without).contains("mpd is not on this device"));
    without = platform;
    without.services["mpd"].roles = {"Navigation"};
    CHECK(ivx::unmet(m, without).contains("Music asked, the platform has Navigation"));
    auto mimic = m;
    mimic.services = {{"nina", {"Assistant"}}};
    CHECK(ivx::unmet(mimic, platform).contains("Nina's alone"));
    // Several roles: one part, its streams told apart by media.role; a plugin asks for the same roles, in any order.
    write(table + "phone.yaml", "name: phone\nunit: ivx-phone.service\nsocket: unix:///run/phone\naudio: {roles: [Call, System]}\n");
    write(table + "twice.yaml", "name: twice\nunit: x.service\nsocket: unix:///x\naudio: {roles: [Music, Assistant]}\n");
    platform = ivx::readPlatform(table, {"ivx-view/1"});
    CHECK(platform.services["phone"].roles == QStringList({"Call", "System"}) && !platform.services.count("twice") &&
          platform.refused.join(' ').contains("twice.yaml: audio.roles: Assistant is a part of its own"));
    auto caller = m;
    caller.services = {{"phone", {"System", "Call"}}};
    CHECK(ivx::unmet(caller, platform).isEmpty());
    caller.services = {{"phone", {"Call"}}};
    CHECK(ivx::unmet(caller, platform).contains("audio role Call asked, the platform has Call, System"));
    caller.services = {{"phone", {"Call", "System", "Assistant"}}};
    CHECK(ivx::unmet(caller, platform).contains("Nina's alone"));
    CHECK(ivx::readPlatform("/nonexistent", {}).services.empty());
    std::puts("PASS the platform's table, and a missing facility, system part or role named");

    // What the image says of itself: installing is allowed only by a valid file that says so.
#if defined(__x86_64__)
    const QByteArray here = "x86_64", other = "aarch64";
#else
    const QByteArray here = "aarch64", other = "x86_64";
#endif
    const auto file = root + "/../platform.yaml";
    const auto device = [&](const QByteArray& text) { write(file, text); return ivx::readDevice(file); };
    const QByteArray image = "build: agl-1\nmachine: " + here + "\nqt: 6.12.0\nfacilities: [ivx-view/1]\n"
                             "plugins: {install: true, listing: {repo: a/b, commit: " + QByteArray(40, 'a') + "}}\n";
    const auto d = device(image);
    CHECK(d.problem.isEmpty() && d.install && d.build == "agl-1" && d.machine == here && d.qt == "6.12.0");
    CHECK(d.facilities == QStringList{"ivx-view/1"} && d.repo == "a/b" && d.commit == QString(40, 'a'));
    CHECK(!device(image.left(image.indexOf("plugins:"))).install && ivx::readDevice(file).problem.isEmpty());
    const struct { QByteArray from, to; const char* why; } bad[] = {
        {"install: true", "install: yes", "true or false"}, {"install: true, ", "", "true or false"},
        {"machine: " + here, "machine: " + other, "not this one's"}, {"qt: 6.12.0", "qt: 6.12", "qt is not valid"},
        {"build: agl-1\n", "", "build is missing"}, {QByteArray(40, 'a'), "main", "commit is not valid"},
        {"a/b", "https://a/b", "repo is not valid"}, {"build:", "extra: 1\nbuild:", "unknown key platform.extra"}};
    for (const auto& c : bad) {
        const auto got = device(QByteArray(image).replace(c.from, c.to));
        if (got.install || !got.problem.contains(c.why)) { qCritical() << c.to << got.install << got.problem; return 1; }
    }
    CHECK(!ivx::readDevice(root + "/nothing.yaml").install && !ivx::readDevice(root + "/nothing.yaml").problem.isEmpty());
    CHECK(ivx::pluginRoots("i", "v", d) == QStringList({"i", "v"}) && ivx::pluginRoots("i", "v", {}) == QStringList{"i"});
    std::puts("PASS platform.yaml: installed plugins are read only where a valid file allows it");

    // Two roots: the image's name wins, even over nothing readable; hidden folders are the installer's.
    for (const auto* dir : {"/r/image/one", "/r/image/both", "/r/var/both", "/r/var/two", "/r/var/.new"})
        QDir().mkpath(root + dir);
    QStringList seen;
    for (const auto& p : ivx::pluginDirs({root + "/r/image", root + "/r/var"}))
        seen << QFileInfo(p.path).dir().dirName() + "/" + p.name + (p.shadowed ? "!" : "");
    CHECK(seen == QStringList({"image/both", "image/one", "var/both!", "var/two"}));
    std::puts("PASS two roots: a name of the image is the image's");
}
