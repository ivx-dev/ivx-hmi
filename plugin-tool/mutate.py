#!/usr/bin/env python3
"""Mutation check for the installer (run by hand, not by CI): each entry takes one
rule away and expects //tests/plugin-tool to fail. The source is restored. Never
two at once in one checkout. Exit 0 when every mutation is killed.

    python3 plugin-tool/mutate.py [NAME-PART]
"""
import pathlib, re, subprocess, sys

root = pathlib.Path(__file__).resolve().parent.parent
L, S, C = "plugin-tool/Listing.cpp", "plugin-tool/Store.cpp", "plugin-tool/main.cpp"
M = [
 (L, "the hash not compared", "if (hash != file.sha256)", "if (false)"),
 (L, "no bound on a file's size", "if (size > limit)", "if (false)"),
 (L, "a short file accepted", "if (out.size() != file.size)", "if (false)"),
 (L, "a redirect followed", "QNetworkRequest::ManualRedirectPolicy", "QNetworkRequest::NoLessSafeRedirectPolicy"),
 (L, "hidden names and .. accepted", '"[A-Za-z0-9_-][A-Za-z0-9._-]*(/[A-Za-z0-9_-][A-Za-z0-9._-]*){0,7}"', '"[A-Za-z0-9_./-]*"'),
 (L, "a withdrawn version installed", "if (listed.withdrawn.isEmpty()) return listed;", "return listed;"),
 (S, "the image's name installed over", 'if (carried().contains(p.name)) return "the image has a plugin of this name";', ""),
 (S, "a target not looked at", 'if (!p.targets.contains("ivx")) return "it is not for ivx";', ""),
 (S, "a need looked at only after the download", "if (!device_.facilities.contains(need)) return", "if (false) return"),
 (S, "a system part looked at only after the download", "if (!platform_.services.count(service)) return", "if (false) return"),
 (S, "another Qt accepted", 'p.views.contains(device_.machine + " " + device_.qt))\n        return', "true)\n        return"),
 (S, "what a removed plugin kept is left", "else if (kept.exists()) clear(", "else if (false) clear("),
 (S, "a circle followed", "if (path.contains(name)) throw", "if (false) throw"),
 (S, "the manifest's needs not checked", "if (const auto why = unmet(m, platform_); !why.isEmpty()) throw fault(why);", ""),
 (S, "the manifest's version not compared", "if (m.version != plugin.version) throw", "if (false) throw"),
 (S, "the listing's flags not compared", "if (m.preinstalled != plugin.preinstalled || m.removable != plugin.removable)", "if (false)"),
 (S, "removed though it belongs to the car", "!its.manifest.removable)", "false)"),
 (S, "rules installed", "if (m.rules) throw", "if (false) throw"),
 (S, "any file in a persona", 'if (!frame.match(file).hasMatch()) return', "if (false) return"),
 (S, "a persona without its credit", "if (!must.isEmpty()) return", "if (false) return"),
 (S, "a persona with no face", "if (faces.isEmpty()) return", "if (false) return"),
 (S, "a face that is never at rest", 'if (!QFileInfo::exists(dir + "/" + face + "/neutral.webp")) return', "if (false) return"),
 (S, "a persona of any size", "return size > 8 << 20", "return size > 8ll << 40"),
 (S, "another plugin's view", "if (const auto why = viewProblem(m); !why.isEmpty()) throw fault(why);", ""),
 (S, "one QML module for two plugins", "its.qml == m.qml", "false"),
 (S, "one id for two plugins", "if (m.id && its.id == m.id)", "if (false)"),
 (S, "one id for two that come together", "places_.installed, staging()}", "places_.installed}"),
 (S, "an update from another listing", "if (listingOf(its) != listingOf(from)) throw", "if (false) throw"),
 (S, "an update though nobody knows from where", "if (its.isEmpty()) throw", "if (false) throw"),
 (S, "sources installed", 'if (p.sources) return "it', 'if (false) return "it'),
 (S, "check: an empty tree is right", "if (dirs.isEmpty()) throw", "if (false) throw"),
 (S, "check: one id for two", "if (const auto [first, is] = ids.emplace(m.id, dir.name); !is)", "if (const auto [first, is] = ids.emplace(m.id, dir.name); false)"),
 (S, "check: one QML module for two", "if (const auto [first, is] = modules.emplace(m.qml, dir.name); !is)", "if (const auto [first, is] = modules.emplace(m.qml, dir.name); false)"),
 (S, "check: Nina's part not looked at", 'ninaProblem(dir.path + "/nina"); !why.isEmpty())', 'ninaProblem(dir.path + "/nina"); false)'),
 (S, "check: this machine's view in another's image", "readPlugin(dir.path, device.machine)", "readPlugin(dir.path)"),
 (S, "check: a wrong table of the platform", "QStringList wrong = platform.refused;", "QStringList wrong;"),
 (S, "every machine's view installed", 'return f.path.startsWith("view/") && ', "return false && "),
 ("plugin-tool/Store.h", "written in place", '"/.new" + (name.isEmpty() ? "" : "/" + name)', '(name.isEmpty() ? "/.new" : "/" + name)'),
 (S, "two at once", "if (::flock(lock_, LOCK_EX | LOCK_NB) != 0)", "if (false)"),
 (S, "leftovers stay in the way", 'throw Refused("another ivx-plugin is at work");\n    clear(staging());', 'throw Refused("another ivx-plugin is at work");'),
 (S, "leftovers of a refusal stay", "        QDir(staging()).removeRecursively();\n", ""),
 (S, "removed though needed", "if (brings.contains(name)) throw", "if (false) throw"),
 (S, "the image's removed", 'if (carried().contains(name)) throw Refused(name + " is the image\'s and cannot be removed");', ""),
 (S, "remove on any image", "if (!device_.install) throw", "if (false) throw"),
 (S, "verify: a changed file", "else if (hash.result().toHex() != file.sha256)", "else if (false)"),
 (S, "verify: an added file", "for (const auto& path : there)", "for (const auto& path : QStringList())"),
 (S, "verify: a link", "else if (QFileInfo(in).isSymLink())", "else if (false)"),
 (C, "the network asked before the image", "if (!device.install)  // before", "if (false)  // before"),
 (C, "a branch accepted", "else if (!QRegularExpression(\"\\\\A[0-9a-f]{40}\\\\z\").match(commit).hasMatch())", "else if (false)"),
]


def main():
    only = sys.argv[1] if len(sys.argv) > 1 else ""
    bad = run = 0
    for path, name, old, new in M:
        if only not in name:
            continue
        source = root / path
        text = source.read_text()
        run += 1
        if text.count(old) != 1:
            print(f"BAD       {name}: pattern found {text.count(old)} times", flush=True)
            bad += 1
            continue
        try:
            source.write_text(text.replace(old, new))
            p = subprocess.run(["nice", "scripts/bazel", "test", "--lockfile_mode=error", "--jobs=3",
                                "//tests/plugin-tool:tool_test"], cwd=root, capture_output=True, text=True)
        finally:
            source.write_text(text)
        said = p.stdout + p.stderr
        if p.returncode == 0 or "FAILED TO BUILD" in said or "did NOT complete" in said:
            print(f"{'SURVIVED' if p.returncode == 0 else 'NOBUILD '}  {name}", flush=True)
            bad += 1
            continue
        log = (root / "bazel-testlogs/tests/plugin-tool/tool_test/test.log").read_text(errors="replace")
        print(f"killed    {name}: line {', '.join(re.findall(r'Failed at ([0-9]+)', log)) or 'none, crashed or timed out'}", flush=True)
    print(f"{run} mutations run, {bad} not killed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
