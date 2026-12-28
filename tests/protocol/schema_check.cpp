// protocol/plugin.schema.json against the reader (ivi-core/Plugin.cpp): the same verdict on every manifest that manifest_check.cpp
// reads, as it is and as it will be, and on every plugin.yaml of this repository. What the two may differ in is listed here, in
// `unsaid`, `coming` and `stricter`, as in protocol/README.md; a difference that is in none of them fails.
//
//     schema_check SCHEMA PLUGIN.YAML...
#include "Plugin.h"
#include "Schema.h"
#include "Yaml.h"
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <cstdio>

struct Seen {
    QByteArray text;
    ivx::PluginRead read;
};
static QList<Seen> seen;

namespace ivx {
static PluginRead readPluginSeen(const QString& directory) {
    const auto read = readPlugin(directory);
    QFile file(directory + "/plugin.yaml");
    if (file.open(QIODevice::ReadOnly)) seen.append({file.readAll(), read});
    return read;
}
}  // namespace ivx

// The reader's own test, whole (CMakeLists.txt): each manifest that it reads is noted above.
#define main manifest_main
#define readPlugin readPluginSeen
#include "manifest_cases.h"
#undef readPlugin
#undef main

// Refused by the reader for what a schema of one file cannot say: names compared with each other, and files beside it.
static const char* const unsaid[] = {
    "name .* is not the directory's",
    "view\\.library: no view/.*", "view\\.library is outside the plugin", "view\\.web: no web/.*",
    "view\\.presentations: twice: .*", "view\\.menu: twice: .*", "settings: twice: .*", "system\\.services: twice: .*",
    "view\\.default_view is not one of view\\.views", "view\\.(menu|view)_of names another plugin",
    "system\\.units: .* is not a unit of .*'s own .*", "a persona's name is persona- and provides\\.persona",
};
// Refused by a reader from before the settings page had a menu; the schema has it already. To go when Plugin.cpp takes it.
static bool coming(const Seen& one) {
    const auto view = (*ivx::parseYaml(one.text, nullptr))["view"];
    QStringList kinds;
    for (const auto& p : view["presentations"].toArray()) kinds << p.toObject()["kind"].toString();
    return one.read.reason == "view.menu is of a plugin with a launcher" && view["launcher"] == false && kinds.contains("settings") && !kinds.contains("full");
}

static bool among(const QString& reason) {
    for (const auto* rule : unsaid)
        if (QRegularExpression(QString("\\A(?:%1)\\z").arg(rule)).match(reason).hasMatch()) return true;
    return false;
}

int main(int argc, char** argv) {
    CHECK(argc > 2);
    if (manifest_main()) return 1;
    const auto files = QStringList(argv + 1, argv + argc);
    QFile text(files[0]);
    CHECK(text.open(QIODevice::ReadOnly));
    const auto schema = QJsonDocument::fromJson(text.readAll()).object();
    CHECK(!schema.isEmpty());
    // The validator knows some of JSON Schema: a word it does not know would be a rule that nobody checks.
    const auto unknown = Schema(schema).unknown();
    if (!unknown.isEmpty()) { qCritical() << "Schema.h does not know" << unknown; return 1; }

    // A key that the reader has and no manifest here uses would be seen by nobody. The reader tells its keys of `system` alone.
    auto keys = schema["$defs"].toObject()["system"].toObject()["properties"].toObject().keys(), its = ivx::systemKeys();
    keys.sort();
    its.sort();
    CHECK(keys == its);

    // Those of this repository, each beside empty files of the names it gives.
    const auto shipped = seen.size();
    for (const auto& name : files.mid(1)) {
        QFile file(name);
        CHECK(file.open(QIODevice::ReadOnly));
        auto yaml = file.readAll();
        yaml.replace("@PACKAGE@", "my-radio").replace("@CLS@", "MyRadio").replace("@ID@", "9");  // the template's
        const auto its = ivx::parseYaml(yaml, nullptr);
        CHECK(its);
        const auto view = (*its)["view"];
        const auto folder = root + "/shipped/" + (*its)["name"].toString();
        write(folder + "/plugin.yaml", yaml);
        for (const auto* machine : {"x86_64", "aarch64"})
            write(folder + "/view/" + machine + "/" + (*its)["version"].toString() + "/" + view["library"].toString("none"), "");
        write(folder + "/web/index.html", "");
        for (const auto& p : view["presentations"].toArray()) {
            if (const auto page = p.toObject()["page"].toString(); !page.isEmpty()) write(folder + "/web/" + page.section('?', 0, 0), "");
            if (const auto before = p.toObject()["before"].toString(); !before.isEmpty()) write(folder + "/web/" + before, "");
        }
        const auto read = ivx::readPluginSeen(folder);
        if (read.outcome == PluginRead::Refused) { qCritical() << name << read.reason; return 1; }
    }

    // More than manifest_check.cpp has: rules of the reader that its cases do not reach, and forms they do not have.
    const QByteArray last = "    - {id: card, kind: card}\n", launcher = "  launcher: true";
    const struct { QByteArray from, to; } more[] = {
        {"id: 7\n", "id: 7\nremovable: false\n"}, {"id: 7\n", "id: 7\npreinstalled: true\nremovable: false\n"}, {"id: 7\n", "id: 7\npreinstalled: 1\n"},
        {"targets: [host, ivx]\n", ""}, {"targets: [host, ivx]", "targets: [ivx, ivx]"}, {"version: 0.1.0\n", ""}, {"version: 0.1.0", "version: 0.1"},
        {"version: 0.1.0", "version: \"0/1\""}, {"settings:\n", "settings: []\nothers:\n"}, {"hosts: [", "hosts: [Api.example.org, "},
        {last, "    - {id: pane, kind: pane, folded: returns, parked: true, priority: 1, head: false, edge: true}\n"},
        {last, "    - {id: pane, kind: pane, folded: stays, on_full: fold}\n"}, {last, last + "    - {id: settings, kind: settings}\n"},
        {last, "    - {id: card, kind: card, web: true}\n"}, {last, "    - {id: card, kind: card, web: false}\n"},
        {last, "    - {id: settings, kind: settings, web: true}\n"}, {last, "    - {id: card, kind: card, before: a.js, page: a.html}\n"},
        {last, "    - {id: card, kind: card, edge: true, head: false}\n"}, {"  qml: TestRadio.View\n", ""}, {"  qml: TestRadio.View\n", "  web: true\n"},
        {"  qml: TestRadio.View\n", "  qml: TestRadio.View\n  web: true\n"}, {"memory_mb: 48", "memory_mb: 7"}, {"memory_mb: 48", "memory_mb: 48.0"},
        {"{role: Music}", "{roles: [Music, Call]}"}, {"{role: Music}", "{roles: [Assistant]}"}, {"{role: Music}", "{}"},
        {launcher, "  launcher: false"}, {launcher, "  launcher: false\n  view_of: {plugin: agenda, id: a, name: A}"},
        {launcher, "  launcher: false\n  menu_of: {plugin: agenda, under: \"\", id: a, name: A}"}, {launcher, "  launcher: false\n  menu_of: {plugin: agenda, under: a/b/c/d, id: a, name: A}"},
        {launcher, launcher + "\n  menu: {}"}, {launcher, launcher + "\n  menu: {items: [{id: a, name: A}]}\n  default_view: a"},
        {launcher, launcher + "\n  views: [{id: a, name: A, icon: a}, {id: b, name: A, icon: a}, {id: c, name: A, icon: a}, {id: d, name: A, icon: a}, {id: e, name: A, icon: a}, {id: f, name: A, icon: a}, "
                              "{id: g, name: A, icon: a}, {id: h, name: A, icon: a}, {id: i, name: A, icon: a}]"},
        {launcher, launcher + "\n  menu: {items: [{id: a, name: A, items: [{id: b, name: B, items: [{id: c, name: C}]}]}]}"},
    };
    write(root + "/test-radio/web/index.html", "");
    for (const auto& c : more) {
        CHECK(good.count(c.from) == 1);
        write(root + "/test-radio/plugin.yaml", QByteArray(good).replace(c.from, c.to));
        ivx::readPluginSeen(root + "/test-radio");
        // The same of a plugin whose view is pages.
        write(root + "/test-radio/plugin.yaml", QByteArray(good).replace(c.from, c.to).replace("  qml: TestRadio.View\n", "  web: true\n").replace("ivx-view/1", "web-view/1"));
        ivx::readPluginSeen(root + "/test-radio");
    }

    int taken = 0, refused = 0, notYaml = 0, notSaid = 0, wrong = 0;
    for (const auto& one : seen) {
        QString error;
        const auto its = ivx::parseYaml(one.text, &error);
        if (!its) {  // before any schema
            CHECK(one.read.outcome == PluginRead::Refused);
            ++notYaml;
            continue;
        }
        const bool reads = one.read.outcome != PluginRead::Refused;
        const auto says = Schema(schema).problem(*its);
        if (says.isEmpty() == reads) {
            ++(reads ? taken : refused);
        } else if (!reads && (among(one.read.reason) || coming(one))) {
            ++notSaid;
        } else {
            ++wrong;
            qCritical().noquote() << "The reader" << (reads ? "takes" : "refuses, " + one.read.reason) << "and the schema" << (says.isEmpty() ? "takes" : "refuses, " + says) << ":\n" << one.text;
        }
    }
    CHECK(!wrong);
    CHECK(shipped > 150 && taken > 30 && refused > 100);
    std::printf("PASS %d manifests taken by both, %d refused by both; %d not YAML, %d refused for what a schema cannot say\n", taken, refused, notYaml, notSaid);

    // Where the schema asks more than the reader, which takes these and loses what they say. One that the reader refuses by now goes
    // from here and from protocol/README.md.
    const struct { QByteArray text; const char* why; } stricter[] = {
        {"name: test-radio\ntargets: [ivx]\nversion: 0.1\n", "a version that YAML reads as a number is no version"},
        {"name: test-radio\ntargets: [ivx]\ndescription: [a]\n", "a description that is no text is none"},
        {"name: test-radio\ntargets: [ivx]\ncategory: 7\n", "a category that is no text is none"},
        {QByteArray(good).replace(launcher, "  launcher: false\n  menu_of: {plugin: agenda, under: 7, id: a, name: A}"), "under, no text, is the root"},
        {"name: a-name-of-more-than-31-characters\ntargets: [ivx]\n", "PluginAttach.name holds 31: its process is never known"},
    };
    for (const auto& c : stricter) {
        const auto name = (*ivx::parseYaml(c.text, nullptr))["name"].toString();
        write(root + "/" + name + "/plugin.yaml", c.text);
        const auto got = ivx::readPlugin(root + "/" + name);
        if (got.outcome == PluginRead::Refused || Schema(schema).problem(*ivx::parseYaml(c.text, nullptr)).isEmpty()) {
            qCritical() << "no longer a difference:" << c.why << got.reason;
            return 1;
        }
    }
    std::printf("PASS %zu that the reader takes and the schema does not, as protocol/README.md says\n", std::size(stricter));
}
