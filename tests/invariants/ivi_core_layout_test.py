#!/usr/bin/env python3
"""IVI Core is layout only (ivx-docs IVX_Invariants INV-2): //tests/invariants:ivi_core_layout_test.

    python3 tests/invariants/ivi_core_layout_test.py [--art IVX/manifests/ivi_core.art]    the tree's ivi-core/, by hand

The owner, 27 Dec 2026: the settings presenter is Nina's; actions go view -> Nina -> service; no TIPC or logic is added to IVI
Core. IVI Core keeps the layout model, the plugin registry and its own CorePort operations. It links no service client
(vehicle, audio, phone, Nina's API), opens no other TIPC service and starts no process.

What is read in ivi-core/ (its packages ivi-core, ivi-core/node, ivi-core/web), each against ivi_core_layout.allow:
  dep      every label of another package in its BUILD files (visibility and load() aside)
  link     every library of its CMake files: Qt6 components, target_link_libraries, pkg_check_modules
  include  every #include that is not its own header (a file of ivi-core/) nor the C++ standard library (<name>)
  call     every line that starts or ends a process or opens a socket: QProcess, fork/exec/system/popen/posix_spawn, kill,
           socket(AF_..),
           QLocalSocket/QTcpSocket/QUdpSocket/QNetworkAccessManager/QWebSocket; named FILE:WHAT
  op       every request CorePort handles (CoreNode.cc), the same set as its generated header lib/CorePort.hh says, and
           with --art the same as the model's (ivx manifests/ivi_core.art: PluginAttach and CarPluginList's operations)
           (by hand for now: ivx-hmi's @ivx pin, e76d60b, is older than ivi_core.art. When the pin passes it, the .art is
           given to this Bazel test as --art too.)

ivi_core_layout.allow has two kinds of line:
  ok   KIND NAME WHY                  layout's own (NAME may end in * for a prefix)
  out  KIND NAME COUNT WHY            an exception to remove, with what removes it. COUNT is exact (dep, include: how many
                                      times; call: how many lines; op: 1): more fails, and fewer fails until it is lowered.
An ok or out line that matches nothing fails too: take it away.
"""
import argparse
import pathlib
import re
import sys
import unittest

HERE = pathlib.Path(__file__).resolve().parent
PACKAGES = ["ivi-core", "ivi-core/node", "ivi-core/web"]
SOURCE = (".cpp", ".h", ".cc", ".hh")
CALLS = [("QProcess", r"\bQProcess\b"), ("fork", r"\b(v?fork)\s*\("), ("exec", r"\bexec[lv]p?e?\s*\("),
         ("system", r"(?<![\w.])system\s*\("), ("popen", r"\bpopen\s*\("), ("kill", r"(?<![\w.])kill\s*\("), ("posix_spawn", r"\bposix_spawnp?\s*\("),
         ("QLocalSocket", r"\bQLocalSocket\b"), ("QTcpSocket", r"\bQTcpSocket\b"), ("QUdpSocket", r"\bQUdpSocket\b"),
         ("QNetworkAccessManager", r"\bQNetworkAccessManager\b"), ("QWebSocket", r"\bQWebSocket\b")]
SOCKET = re.compile(r"\bsocket\s*\(\s*(AF_\w+)")


def strip_c(text):
    """C++ without comments and string literals' insides, line for line."""
    keep = lambda m: "\n" * m.group().count("\n")
    text = re.sub(r"/\*.*?\*/", keep, text, flags=re.S)
    text = re.sub(r'"(?:\\.|[^"\\\n])*"', '""', text)
    return re.sub(r"//.*", "", text)


def deps(build):
    """Labels of other packages in a BUILD file, with how often; visibility lists and load() aside."""
    build = re.sub(r"#.*", "", build)
    build = re.sub(r"visibility\s*=\s*\[[^\]]*\]", "", build)
    build = re.sub(r"load\([^)]*\)", "", build)
    out = {}
    for label in re.findall(r'"((?://|@)[^"]+)"', build):
        out[label] = out.get(label, 0) + 1
    return out


def links(cmake):
    """Libraries of a CMake file: Qt6::COMPONENT of find_package, target_link_libraries' items, pkg_check_modules' names."""
    cmake = re.sub(r"#.*", "", cmake)
    out = {}
    def add(x):
        out[x] = out.get(x, 0) + 1
    for comps in re.findall(r"find_package\(\s*Qt6\b[^)]*?COMPONENTS\s+([^)]*)\)", cmake):
        for c in comps.split():
            if c not in ("REQUIRED", "OPTIONAL_COMPONENTS"):
                add(f"Qt6::{c}")
    for body in re.findall(r"target_link_libraries\(\s*\S+\s+([^)]*)\)", cmake):
        for item in body.split():
            if item not in ("PUBLIC", "PRIVATE", "INTERFACE"):
                add(item)
    for body in re.findall(r"pkg_check_modules\(\s*\S+\s+([^)]*)\)", cmake):
        for item in body.split():
            if item not in ("REQUIRED", "IMPORTED_TARGET", "GLOBAL", "QUIET"):
                add(f"pkg:{item}")
    return out


def includes(path, text, own):
    """The includes of a file that are not its own (a header of ivi-core/) nor the standard library's."""
    out = {}
    for quote, name in re.findall(r'^\s*#\s*include\s*([<"])([^>"]+)[>"]', text, flags=re.M):
        if quote == "<" and "/" not in name and "." not in name and name[:1].islower():
            continue                                   # <vector>, <mutex>: C++'s own (Qt's <QObject> is not)
        if quote == '"' and "/" not in name and (name in own or name.endswith(".moc")):
            continue                                   # a header of ivi-core/ itself, or moc's of one of its files
        key = f"<{name}>" if quote == "<" else name
        out[key] = out.get(key, 0) + 1
    return out


def calls(path, text):
    """FILE:WHAT -> lines, of what starts a process or opens a socket."""
    out, name = {}, path.split("/")[-1]
    for line in strip_c(text).splitlines():
        hits = {what for what, rx in CALLS if re.search(rx, line)} | {f"socket({f})" for f in SOCKET.findall(line)}
        for what in hits:
            k = f"{name}:{what}"
            out[k] = out.get(k, 0) + 1
    return out


# In the model still, and no code of ours has it: a second marketplace's address. It goes from ivx's ivi_core.art with the next plugin interface.
UNUSED = {"CarMarketSource"}


def handled(core_node):
    """The requests CorePort handles, in CoreNode.cc."""
    return set(re.findall(r"\bCorePort::handle_(?:call|cast)\(\s*const\s+(\w+)\s*&", core_node))


def declared(header):
    """The requests the generated CorePort.hh declares."""
    return set(re.findall(r"\bhandle_(?:call|cast)\(\s*const\s+(\w+)\s*&\s*req\b", header))


def modelled(art):
    """The requests of the model: PluginAttach (PluginCore, ivx_plugin.art) and CarPluginList's operations."""
    m = re.search(r"interface\s+clientServer\s+CarPluginList\s*\{(.*?)\n\}", art, flags=re.S)
    assert m, "no interface CarPluginList in the .art"
    return {"PluginAttach"} | set(re.findall(r"operation\s+\w+\s*\(\s*in\s+request\s*:\s*(\w+)\s*\)", m.group(1)))


def read_allow(text):
    """{(kind, name): ("ok"|"out", count or None, why, line)}, faults of its own lines."""
    allow, faults = {}, []
    for n, line in enumerate(text.splitlines(), 1):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        p = line.split(None, 3)
        if p[0] == "out":
            p = line.split(None, 4)
            if len(p) < 5 or not p[3].isdigit() or p[1] not in KINDS or len(p[4].split()) < 3:
                faults.append(f"ivi_core_layout.allow:{n}: wants out KIND NAME COUNT WHY: {line}")
                continue
            entry = ("out", int(p[3]), p[4], n)
        elif p[0] == "ok":
            if len(p) < 4 or p[1] not in KINDS:
                faults.append(f"ivi_core_layout.allow:{n}: wants ok KIND NAME WHY: {line}")
                continue
            entry = ("ok", None, p[3], n)
        else:
            faults.append(f"ivi_core_layout.allow:{n}: a line is ok or out: {line}")
            continue
        if (p[1], p[2]) in allow:
            faults.append(f"ivi_core_layout.allow:{n}: {p[1]} {p[2]} twice")
        allow[(p[1], p[2])] = entry
    return allow, faults


KINDS = ("dep", "link", "include", "call", "op")


def matching(allow, kind, name):
    if (kind, name) in allow:
        return (kind, name)
    for (k, pat) in allow:
        if k == kind and pat.endswith("*") and allow[(k, pat)][0] == "ok" and name.startswith(pat[:-1]):
            return (k, pat)
    return None


def judge(found, allow):
    """found: {kind: {name: count}}. What is wrong."""
    faults, used = [], set()
    for kind in KINDS:
        for name, count in sorted(found.get(kind, {}).items()):
            key = matching(allow, kind, name)
            if key is None:
                faults.append(f"{kind} {name}: not layout's (INV-2): IVI Core keeps the layout, the registry and CorePort; "
                              f"a service goes view -> Nina -> service")
                continue
            used.add(key)
            state, want, _, n = allow[key]
            if state == "out" and count != want:
                faults.append(f"{kind} {name}: {count} now, {want} listed (ivi_core_layout.allow:{n}): "
                              + ("it grew: take it away, not more of it" if count > want else "lower its number"))
    for key, (state, _, _, n) in allow.items():
        if key not in used:
            faults.append(f"ivi_core_layout.allow:{n}: {state} {key[0]} {key[1]} matches nothing: take its line away")
    return faults


def gather(files):
    """files {repo path: text} -> {kind: {name: count}}."""
    own = {p.split("/")[-1] for p in files}
    found = {k: {} for k in KINDS}
    def add(kind, d):
        for k, v in d.items():
            found[kind][k] = found[kind].get(k, 0) + v
    for path, text in files.items():
        name = path.split("/")[-1]
        if name == "BUILD.bazel":
            add("dep", deps(text))
        elif name == "CMakeLists.txt":
            add("link", links(text))
        elif path.endswith(SOURCE):
            add("include", includes(path, text, own))
            add("call", calls(path, text))
    core = next((t for p, t in files.items() if p.endswith("ivi-core/node/CoreNode.cc")), "")
    found["op"] = {m: 1 for m in handled(core)}
    return found


def repo_path(given):
    s = str(given).replace("\\", "/")
    i = s.find("ivi-core/")
    if i >= 0:
        return s[i:]
    i = s.find("plugins/common/")
    return s[i:] if i >= 0 else s


def given():
    ap = argparse.ArgumentParser()
    ap.add_argument("--allow", default=str(HERE / "ivi_core_layout.allow"))
    ap.add_argument("--header")
    ap.add_argument("--art")
    ap.add_argument("files", nargs="*")
    a = ap.parse_args()
    root = HERE.parents[1]
    if a.files:
        paths = [pathlib.Path(f) for f in " ".join(a.files).split()]
        header = pathlib.Path(a.header)
    else:   # by hand, in the tree
        paths = [p for p in sorted((root / "ivi-core").rglob("*")) if p.is_file()]
        header = root / "plugins/common/lib/CorePort.hh"
        paths = [p.relative_to(root) for p in paths]
        paths = [root / p for p in paths]
    files = {}
    for p in paths:
        r = repo_path(p if a.files else p.relative_to(root))
        if r.split("/")[-1] in ("BUILD.bazel", "CMakeLists.txt") or r.endswith(SOURCE):
            files[r] = p.read_text(errors="replace")
    art = pathlib.Path(a.art).read_text() if a.art else None
    return files, header.read_text(), art, pathlib.Path(a.allow).read_text()


class Rule(unittest.TestCase):
    """The reading itself, on texts made here."""

    def test_deps(self):
        b = 'load("@x//:y.bzl", "z")\ncc_library(name = "a", deps = ["//keyboard:node", ":own", "@pero_theia//rt"],\n' \
            '  visibility = ["//visibility:public"])  # "//not:this"\n'
        self.assertEqual(deps(b), {"//keyboard:node": 1, "@pero_theia//rt": 1})

    def test_links(self):
        c = "find_package(Qt6 6.12 REQUIRED COMPONENTS Network Quick)\ntarget_link_libraries(x PUBLIC Qt6::Quick Qt6::Network)\n" \
            "pkg_check_modules(YAML REQUIRED IMPORTED_TARGET GLOBAL yaml-0.1)\n"
        self.assertEqual(links(c), {"Qt6::Network": 2, "Qt6::Quick": 2, "pkg:yaml-0.1": 1})

    def test_includes(self):
        t = '#include "Registry.h"\n#include <vector>\n#include <QObject>\n#include "lib/KeyboardEar.hh"\n#include <sys/un.h>\n'
        self.assertEqual(includes("a.cc", t, {"Registry.h"}), {"<QObject>": 1, "lib/KeyboardEar.hh": 1, "<sys/un.h>": 1})

    def test_calls(self):
        t = 'QProcess p; // QProcess in a comment\nint s = ::socket(AF_UNIX, 0, 0);\nlog("fork()");\nstd::system("x");\n' \
            'execvp(a, b);\nsys.system(1);\n'
        self.assertEqual(calls("x/A.cpp", t), {"A.cpp:QProcess": 1, "A.cpp:socket(AF_UNIX)": 1, "A.cpp:system": 1, "A.cpp:exec": 1})

    def test_ops(self):
        self.assertEqual(handled("A CorePort::handle_call(const PluginAttach& m, S& s) {}\nB DialPort::handle_cast(const X& m"),
                         {"PluginAttach"})
        self.assertEqual(declared("    PluginAttached handle_call(const PluginAttach& req,\n"), {"PluginAttach"})
        art = "interface clientServer CarPluginList {\n    operation Now(in request: CarPluginsNow) returns CarPlugins\n}\n"
        self.assertEqual(modelled(art), {"PluginAttach", "CarPluginsNow"})

    def test_ratchet(self):
        allow, faults = read_allow("ok include <Q* Qt's own headers\nout dep //keyboard:node 1 the voice key: view to Nina\n")
        self.assertFalse(faults)
        self.assertFalse(judge({"include": {"<QObject>": 3}, "dep": {"//keyboard:node": 1}}, allow))
        self.assertTrue(judge({"include": {"<QObject>": 3}, "dep": {"//keyboard:node": 2}}, allow))      # grew
        self.assertTrue(judge({"include": {"<QObject>": 3}}, allow))                                    # gone: take it away
        self.assertTrue(judge({"include": {"<QObject>": 3}, "dep": {"//keyboard:node": 1, "//audio:client": 1}}, allow))
        self.assertTrue(read_allow("out dep //x 1\n")[1])                                               # no reason


class IVICore(unittest.TestCase):
    """ivi-core/ of the tree."""

    @classmethod
    def setUpClass(cls):
        cls.files, cls.header, cls.art, allow = given()
        cls.allow, cls.allow_faults = read_allow(allow)
        cls.found = gather(cls.files)

    def test_every_package_is_given(self):
        builds = {p.rsplit("/", 1)[0] for p in self.files if p.endswith("/BUILD.bazel")}
        self.assertEqual(sorted(set(PACKAGES) - builds), [], "packages of ivi-core whose files did not come")
        self.assertIn("ivi-core/node/CoreNode.cc", self.files)
        self.assertGreaterEqual(sum(p.endswith(SOURCE) for p in self.files), 20)

    def test_allow_list(self):
        self.assertEqual(self.allow_faults, [])

    def test_operations_as_declared(self):
        self.assertEqual(set(self.found["op"]), declared(self.header) - UNUSED, "CoreNode.cc's CorePort and lib/CorePort.hh differ")
        if self.art is not None:
            self.assertEqual(declared(self.header), modelled(self.art), "lib/CorePort.hh and the model differ: generate it again")

    def test_layout_only(self):
        faults = judge(self.found, self.allow)
        self.assertEqual(faults, [], "\n" + "\n".join(faults))


if __name__ == "__main__":
    unittest.main(argv=sys.argv[:1])
