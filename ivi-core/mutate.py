#!/usr/bin/env python3
"""Mutation check for plugins in Core (run by hand, not by CI).

Each entry reverts one rule by a single textual change and expects its test in
//tests/plugin to fail, or the test whose whole label it names. The source is restored afterwards. Never two at once in
one checkout (use a worktree). Exit 0 when every mutation is killed.

    python3 ivi-core/mutate.py [NAME-PART]

MUTATE_JOBS sets Bazel's --jobs (default 8): a shared machine may ask for fewer. IVX_BAZEL_STARTUP: Bazel's startup options, for a
machine whose output root is elsewhere (`--output_user_root=...`).
"""
import os, pathlib, re, subprocess, sys

root = pathlib.Path(__file__).resolve().parent.parent
Y, P, R = "ivi-core/Yaml.cpp", "ivi-core/Plugin.cpp", "ivi-core/Registry.cpp"
# The top bar's menus (ivx-docs IVX-HMI-BAR): the view as IVI Core carries it, and the System UI's side, by //tests/plugin:menus_ui_test.
C = "system-ui/Contracts.h"
H, F, S, B, T = "ivi-core/HostModel.h", "system-ui/FeatureModel.cpp", "system-ui/PresentationHost.cpp", "system-ui/ScreenByWord.cpp", "system-ui/qml/TopBar.qml"
M = [
 (Y, "duplicate keys accepted", 'if (map.contains(key)) return fail("duplicate key " + key);', ""),
 (Y, "anchors accepted", 'if (anchor) return fail("an anchor is not allowed");', ""),
 (Y, "tags accepted", 'if (tag) return fail("a tag is not allowed");', ""),
 (Y, "a second document ignored", 'event.type == YAML_STREAM_END_EVENT || fail("a second document")', "true"),
 (P, "a picture of any size", "bytes.size() > Most", "false"),
 (P, "a picture of any measures", "return width == Side && height == Side;", "return true;"),
 (P, "a picture that moves", ' && !(at(20) & 0x02)', ""),
 (P, "a picture by a link", "!QFileInfo(picture).isSymLink()", "true"),
 (P, "a picture that the manifest does not name", 'root["avatar"] == "avatar.webp"', "true"),
 (R, "a person is not listed", "for (const auto& [name, m] : persons_) add(m);", ""),
 (R, "a person is refused when they come", "persons_.count(name) || off_.count(name)) return say", "off_.count(name)) return say"),
 (R, "a person that went is listed", " + persons_.erase(name)", ""),
 (R, "a person's other version is not read", "turnedAway_.count(name) || persons_.count(name) || off", "turnedAway_.count(name) || off"),
 (R, "what a person needs is not looked at", "person ? unmet(plugin, offered) : QString()", "QString()"),
 (R, "a face of any folder", "&& folder.match(face).hasMatch()", ""),
 (R, "a picture of any plugin's folder", "(persons_.count(plugin) || (off != off_.end() && !off->second.persona.isEmpty())) && folder", "folder"),
 (P, "unknown keys accepted", "if (!known.contains(key))", "if (false)"),
 (P, "the directory's name not compared", "if (m.name != dir.fileName())", "if (false)"),
 (P, "targets not looked at", '.contains("ivx"))\n', '.contains("ivx") && false)\n'),
 (P, "the old module form accepted", 'if (root.contains("module")) throw', "if (false) throw"),
 (P, "a view without an id", "if (!m.id) throw Refusal(\"view: id is missing", "if (false) throw Refusal(\"view: id is missing"),
 (P, "a library outside the plugin", 'if (!m.library.startsWith(dir.canonicalFilePath() + "/"))', "if (false)"),
 (P, "a missing need accepted", "if (!platform.facilities.contains(need))", "if (false)"),
 (P, "the audio role not compared", "if (s->second.role != role)", "if (false)"),
 (R, "the device not checked at activation", "!missing.isEmpty()) return entry->fail(missing);", "false) return entry->fail(missing);"),
 (R, "the nodes' word on a view not asked", "if (const auto problem = nodes_->problem(plugin); !problem.isEmpty())", "if (QString problem; false)", "plugin"),
 (R, "one QML module for two plugins", "std::any_of(entries_.begin(), entries_.end(), taken)", "false"),
 (P, "an installed plugin takes the image's name", "earlier.contains(dir.fileName())", "false"),
 (P, "installed plugins read on every image", "return device.install ? ", "return true ? "),
 (P, "platform.yaml of another machine", "if (!ofAnyMachine && d.machine != Machine)", "if (false)"),
 (R, "one plugin's process for another's", "processes_.find(entry->plugin->id)", "std::prev(processes_.end())", "plugin_ui"),
 (P, "menu: a node twice accepted", 'if (seen.contains(id)) throw', "if (false) throw"),
 (P, "menu: an empty list accepted", 'if (items.isEmpty()) throw Refusal(where + ".items is empty");', ""),
 (P, "menu: a fourth level accepted", 'if (depth >= 3) throw', "if (depth >= 4) throw"),
 (P, "menu: nine items accepted", 'if (items.size() > 8) throw', "if (items.size() > 9) throw"),
 (P, "menu: a node with no page and none below accepted", 'if (!opens(n)) throw', "if (false) throw"),
 (P, "menu: without a launcher accepted", 'if (!launcher.toBool(true)) throw Refusal("view.menu is', 'if (false) throw Refusal("view.menu is'),
 (P, "views: an empty list accepted", 'if (views.isEmpty()) throw Refusal("view.views is empty");', ""),
 (P, "views: a default_view that is none of them accepted", 'throw Refusal("view.default_view is not one of view.views");\n        menu = node(', ";\n        menu = node("),
 (P, "views: the default view not first", "if (item[\"id\"] == first) items.prepend(item); else items.append(item);", "items.append(item);"),
 (P, "views: view_of naming itself accepted", '["plugin"] == name) throw', '["plugin"] == name && false) throw'),
 (P, "menu_of: with a launcher accepted", 'if (launcher.toBool(true)) throw Refusal("view." + key', 'if (false) throw Refusal("view." + key'),
 (P, "menu_of: without a full page accepted", 'if (!kinds.contains("full")) throw Refusal("view." + key', 'if (false) throw Refusal("view." + key'),
 (P, "menu: a node's name not checked", 'o["name"] = string(n, "name", where + ".", Called);', 'o["name"] = n["name"];'),
 (H, "scheme: not of the mode", "return ivx::scheme(mode_);", "return ivx::scheme(\"night\");", "menus_ui"),
 (H, "views: the view not carried to the page", "if (std::exchange(view_, view) != view) emit changed();", "", "menus_ui"),
 (F, "menu: a page of another not in the host's tree", "of->views.insert(at,", "(void)at; QList<ViewDescriptor>().append(", "menus_ui"),
 (F, "menu: a plugin without a page opens no node", "for (const auto& v : app.views) if (v.card) { app.defaultView = v.view; break; }", "", "menus_ui"),
 (C, "menu: a node without a page opens itself", "if (v.view == path) { if (v.card) return path;", "if (v.view == path) { return path;", "menus_ui"),
 (S, "views: a view not given to a page that is opened", "registry_.showView(feature, views_.value(feature));", "", "menus_ui"),
 (B, "views: a view's own name not found", "if (said(word, v.id, v.name))", "if (false)", "menus_ui"),
 (B, "views: Nina's view done when the plugin stands on another", "|| host_.view(id) == view);", "|| true);", "menus_ui"),
 (T, "menu: the ellipse stays open for another launcher", "readonly property bool expanded: !plain && !folded && showing !== null", "readonly property bool expanded: !plain && !folded", "menus_ui"),
 (T, "menu: the root at the root does not fold", "if (expanded && at === \"\") { folded = true; return }", "", "menus_ui"),
 (T, "menu: no breadcrumbs", "readonly property var crumbs: level === \"\" ? []", "readonly property var crumbs: true ? []", "menus_ui"),
 (T, "menu: the others keep their names", "compact: bar.menuOpen !== \"\" && bar.menuOpen !== featureId", "compact: false", "menus_ui"),
 (T, "menu: Nina's node does not move the place in the tree", "if (opening(at) !== showing) at = showing", "", "menus_ui"),
 (T, "views: Agenda's own button not lit", 'readonly property bool lit: expanded && defaultView === ""', "readonly property bool lit: false", "menus_ui"),
 (T, "menu: a node lit for any node of its plugin", "lit: tab.showing !== null && (tab.showing === key || tab.showing.startsWith(key + \"/\"))", "lit: tab.showing !== null", "menus_ui"),
 (T, "views: reduced motion not heeded", "enabled: !tab.still", "enabled: true", "menus_ui"),
 (R, "live: what is here is added again", 'if (find(name)) return QTimer::singleShot(0, this, [done] { done("it is here already"); });', "", "live_ui"),
 (R, "live: the exchanged one does not come back where it was", "if (why.isEmpty()) emit back(name);", "", "live_ui"),
 (R, "live: exchanged without letting the former go", "emit leaving(name);\n", "", "live_ui"),
 (R, "live: taken out, it is still in the list", "entries_.erase(name);\n        reach();", "reach();", "live_ui"),
 (R, "off: read as if it were on", "if (plugin.removable && !plugin.own && offered.off.contains(name)) {", "if (false) {", "live_ui"),
 (R, "off: what belongs to the car is off", "if (plugin.removable && !plugin.own && offered", "if (!plugin.own && offered", "live_ui"),
 (R, "off: it is told as refused", "persons_.count(name) || off_.count(name)) return say", "persons_.count(name)) return say", "live_ui"),
 (R, "off: its next version is not read", "persons_.count(name) || off_.count(name))) return readAgain", "persons_.count(name))) return readAgain", "live_ui"),
 (R, "off: removed, it is still in the list", " + off_.erase(name)", "", "live_ui"),
 (R, "off: a person is there too", "            persons_.erase(name);\n            (off_", "            (off_", "plugin"),
 (R, "off: a person's face is not shown", "(persons_.count(plugin) || (off != off_.end() && !off->second.persona.isEmpty()))", "persons_.count(plugin)", "plugin"),
 (R, "live: a feature's library stays", "setLoadHints({})", "setLoadHints(QLibrary::PreventUnloadHint)", "live_ui"),
 (R, "live: one that keeps a library is exchanged", "if (entry->plugin->restart) return stays(name, done);\n    emit leaving", "emit leaving", "live_ui"),
 (R, "live: one that keeps a library is let go", "if (entry->plugin->restart) return stays(name, done);\n    whenReleased", "whenReleased", "live_ui"),
 (R, "live: what the process said is thrown away", "entries_.erase(name);\n        reach();", "starts_.erase(find(name)->plugin->id);\n        entries_.erase(name);\n        reach();", "//tests/node-plugin:live_test"),
 ("ivi-core/node/CoreNode.cc", "live: a refusal is told as done", "out.reason = why.isEmpty() ? ", "out.reason = true ? ", "//tests/node-plugin:live_test"),
]
# Day and night (ivx-docs IVX-HMI-DAY): the mode as IVI Core carries it, the System UI's Appearance and palettes, the pages' and Live's.
A, SH, TH, LK, PG, IVX = "system-ui/Appearance.h", "system-ui/Shell.h", "system-ui/qml/Theme.qml", "ivi-core/catalog/Look.qml", "ivi-core/web/Page.qml", "ivi-core/web/ivx.js"
UI, CAT, PAGE, THEME = "//tests/system-ui:system_ui_test", "//tests/catalog:catalog_test", "//tests/node-plugin:settings_page_test", "//tests/theme:theme_test"
CARJS, LIVE = "plugins/settings/web/car.js", "plugins/settings/web/live-look.js"
M += [
 (H, "day: the mode not carried to the model", "if (std::exchange(mode_, mode) != mode) emit changed();", "", UI),
 (R, "day: the catalog's Look not told the mode", "        if (entry->engine) paint(*entry->engine, mode);\n", "", UI),
 (R, "day: the models not told a new mode", "        if (entry->model) entry->model->setMode(mode);\n", "", UI),
 (R, "day: Look not set when a plugin's engine is made", "QQmlEngine>();\n        paint(*engine, owner.mode_);\n        if (!plugin->web", "QQmlEngine>();\n        if (!plugin->web", "menus_ui"),
 (R, "day: Look not set when a library plugin's engine is made", "QQmlEngine>();\n        paint(*engine, owner.mode_);\n        component", "QQmlEngine>();\n        component", UI),
 (R, "day: a plugin begun not given the mode", "        model->setMode(owner.mode_);\n", "", UI),
 (A, "day: Light does not hold against DayNightMode", 'if (choice_ == "light") return QStringLiteral("day");', "", UI),
 (A, "day: Dark does not hold against DayNightMode", 'if (choice_ == "dark") return QStringLiteral("night");', "", UI),
 (A, "day: Auto does not follow DayNightMode", 'return daylight_ == "DAY" ? QStringLiteral("day")', 'return false ? QStringLiteral("day")', UI),
 (A, "day: an unknown word taken", 'if (daylight != "DAY" && daylight != "NIGHT") return false;', "", UI),
 (SH, "day: IVI Core not told a change", "[this] { core.setMode(appearance.mode()); }", "[] {}", UI),
 (TH, "day: the Theme's mode not followed", "readonly property color background: pick(day.background, night.background)",
  "readonly property color background: night.background", UI),
 (TH, "day: reduced motion not heeded", "if (reducedMotion)", "if (false)", UI),
 (T, "day: a colour written outside the Theme", "color: onAccent ? Theme.accentText : Theme.text", 'color: onAccent ? Theme.accentText : "#93a1a1"', THEME),
 (LK, "day: the catalog's palette never day", 'palette: mode === "day" ? day : night', "palette: night", CAT),
 (PG, "day: the mode not told to a page", "mode: model.mode", "mood: model.mode", PAGE),
 (IVX, "day: the page's root not given the mode", "root.dataset.mode = this.mode", "void root", PAGE),
 (IVX, "day: the variables of the day palette not given", ":root[data-mode=${mode}]", ":root[data-mode=${mode}-not]", PAGE),
 (CARJS, "day: Live's cards not dressed", "then(({dress}) => dress(sheet))", "then(() => sheet)", PAGE),
 (CARJS, "day: the appearance card lights what was pressed", "if (r?.done && Meant[r.choice]) this.show(r.choice)", "if (true) this.show(choice)", PAGE),
 (CARJS, "day: the appearance card does not read Nina's choice", "            this.showNow()\n            this.read()\n", "            this.showNow()\n", PAGE),
 (CARJS, "day: the appearance card's now not followed", 'ivx.addEventListener("state", this.now)', "void this.now", PAGE),
 (LIVE, "day: Live's veil over her picture too light", "${veil(92)} 0, ${veil(82)} 45%", "${veil(40)} 0, ${veil(30)} 45%", PAGE),
]
# The marketplace's development door (market/README.md): IVI Core's forward, the Settings plugin's, and car.js's, by the settings page's test.
CORE, CARD = "ivi-core/node/CoreNode.cc", "plugins/common/CarPluginsCard.h"
M += [
 (CORE, "door: Source not forwarded", "return s.source(m.server); }", "return {}; }", PAGE),
 (CORE, "door: Source not registered", "        mux_.register_call<system_ivi_core_CarMarketSource, system_ivi_core_CarPluginAnswer>(bound, node_);\n", "", PAGE),
 (CORE, "door: the second marketplace not told", "m.has_source = true;", "m.has_source = false;", PAGE),
 (CORE, "door: its address not told", 'put(m.source.server, second["server"].toString());', "", PAGE),
 (CORE, "door: the address not sent", '{"server", QString::fromUtf8(server)}', '{"server", QString()}', PAGE),
 (CARD, "door: market_source not asked", 'if (call.operation == QLatin1String("market_source")) {', "if (false) {", PAGE),
 (CARD, "door: source not given to the page", "if (r.reply.has_source)", "if (false)", PAGE),
 (CARJS, "door: opened without the door", "!!shop.source && (", "(", PAGE),
 (CARJS, "door: any text is an address", r"/^https?:\/\/\S+$/i.test(arg)", "true", PAGE),
 (CARJS, "door: the second not in the list", "...(shop.source?.server ? [{name: shop.source.server, from: Second}] : [])", "...[]", PAGE),
 (CARJS, "door: Remove does not take it away", 'action === "plugin_market_remove" && !!shop.source.server && arg === shop.source.server', "false", PAGE),
 (CARJS, "door: a refusal not told", 'if (!answer.done) return {error: answer.said || "it was not taken"}', "", PAGE),
 (CARJS, "door: the list not drawn anew", "    await visit()       // what it said is the marketplace's `last`\n    tell(true)\n", "", PAGE),
]


def label(test):
    """A test's whole label: one of //tests/plugin by its first name, or one named in full."""
    return test if test.startswith("//") else f"//tests/plugin:{test}_test"


def main():
    only = sys.argv[1] if len(sys.argv) > 1 else ""
    bad = run = 0
    for path, name, old, new, *by in M:
        if only not in name:
            continue
        source, test = root / path, by[0] if by else "manifest" if path in (Y, P) else "plugin"
        text = source.read_text()
        if text.count(old) != 1:
            print(f"BAD       {name}: pattern found {text.count(old)} times", flush=True)
            bad += 1
            continue
        run += 1
        try:
            source.write_text(text.replace(old, new))
            p = subprocess.run(["nice", "scripts/bazel", *os.environ.get("IVX_BAZEL_STARTUP", "").split(), "test", "--lockfile_mode=error", "--jobs=" + os.environ.get("MUTATE_JOBS", "8"),
                                label(test)], cwd=root, capture_output=True, text=True)
        finally:
            source.write_text(text)
        said = p.stdout + p.stderr
        if p.returncode == 0 or "FAILED TO BUILD" in said or "did NOT complete" in said:
            print(f"{'SURVIVED' if p.returncode == 0 else 'NOBUILD '}  {name}", flush=True)
            bad += 1
            continue
        log = (root / f"bazel-testlogs/{label(test)[2:].replace(':', '/')}/test.log").read_text(errors="replace")
        print(f"killed    {name}: line {', '.join(re.findall(r'Failed at (?:line )?([0-9]+)', log)) or 'none, crashed or timed out'}", flush=True)
    print(f"{run} mutations run, {bad} not killed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
