"""The tests of a plugin that is a node, by its package's name: of this tree's plugins, and of a plugin in a repository of its own,
which loads this file from @ivx_hmi (README.md, "A plugin outside"). Everything of the rig is named here by Label, so that it is
ivx-hmi's wherever the macros are called; a plugin's own parts are named as the caller sees them (@NAME is the plugin's module,
the main one outside)."""

load("@rules_shell//shell:sh_binary.bzl", "sh_binary")
load("@rules_shell//shell:sh_test.bzl", "sh_test")
load("//bazel:qt.bzl", "qt_build")

_RIG = [
    Label("@pero_theia//platform/supervisor/main:supervisor"),
    Label("//audiod:ivx-audiod-fixture"),
    Label("//tests/node-plugin:core_host"),
]
_RUN = Label("//tests/plugin:run.sh")
_DATA = [Label("@noble_pipewire//:ROOT"), Label("@noble_pipewire//:runtime"), Label("@roboto_flex//file")]
_VEHICLE = Label("//vehicle:vehicle-standin")
_INTENTS = Label("//tests/node-plugin/nina:intents-standin")
_GENERAL = Label("//tests/node-plugin:plugin_check")

def _parts(package, node, model = None):
    model = model or package
    return [
        "@%s//:%s.tar" % (package, package.replace("_", "-")),
        "@%s//apps/%sPlugin/main:%s" % (package, node, model),
        "@%s//:config/%s.json" % (package, model),
    ]

# A vehicle's climate behind the Databroker itself, for a plugin with a connection of its own (vehicle/link/simulator.cc).
_SIMULATOR = [Label("//vehicle/link:vehicle-simulator"), Label("//vehicle/link:databroker_program"), Label("//vehicle/link:testdata/key.pub")]
_KEYS = [Label("//vehicle/link:testdata")]

def own_checks(name, srcs, fakes = []):
    """A plugin's own checks, own/NAME.cpp each as :NAME_check, built with the rig's headers and IVI Core's library.

    Args:
      name: of the build.
      srcs: own/*.cpp.
      fakes: the stand-ins they include, a file each; its folder is searched.
    """
    project = Label("//tests/node-plugin:CMakeLists.txt")
    core = Label("//tests/node-plugin:rig_core")
    yaml = Label("@noble_yaml//:ROOT")
    qt_build(
        name = name,
        testonly = True,
        project = project,
        srcs = srcs + fakes + [Label("//tests/node-plugin:rig_headers"), core, yaml],
        outs = [s.split("/")[-1][:-len(".cpp")] + "_check" for s in srcs],
        args = " ".join([
            "\"-DOWN=" + ";".join(["$$top/$(execpath %s)" % s for s in srcs]) + "\"",
            "\"-DFAKES=" + ";".join(["$$top/$$(dirname $(execpath %s))" % f for f in fakes]) + "\"",
            "-DIVI_CORE=$$top/$(execpath %s)" % core,
            "-DYAML_ROOT=$$(cut -d' ' -f2 $(execpath %s))" % yaml,
        ]),
    )

def node_plugin(package, node, nina = False, beside = {}, vehicle = False, databroker = False, served = False, slow = False, intents = False):
    """<package>_test, the general check; and what else there is:

    own/<package>.cpp makes <package>_own_test, and own/<package>_page.cpp <package>_page_test, and own/<package>_probe.cpp <package>_probe_test. With `nina`, <package>_with_nina is the general check
    with her, and own/<package>_nina.cpp makes <package>_own_with_nina: for scripts/with-nina. So does
    own/<package>_judge_nina.cpp <package>_judge_with_nina, with a stand-in judge of its deeds in her core and the
    vehicle's stand-in, which says who sits where; and own/<package>_product_nina.cpp <package>_product_with_nina, with
    her core as a product has it, without a judge. own/<package>_real.cpp makes <package>_real, run by hand: it needs the network.
    The own checks are own_checks' of the same package (:<name>_check).

    Args:
      package: the last word of its Artheia package, and its module's name in MODULE.bazel.
      node: the scaffold's name for it, web_radio's is WebRadio.
      nina: it has a folder nina/.
      beside: package and node of others that run beside it in its own tests.
      served: Nina has its node, and its package is nina_<package>. Without her its stand-in runs (Rig.h), which the
        general check kills; so with her there is only own/<package>_nina.cpp.
      vehicle: it asks the Vehicle Observer, so its stand-in runs too (//vehicle).
      databroker: it reads and sets signals of the vehicle itself, so a simulated one with a Databroker runs too.
      intents: its own test has Nina's stand-in for what its buttons ask of her (nina/standin.cc).
      slow: its page's test takes minutes (settings: every subject in five places, and two minutes of standing still).
    """
    own = native.glob(["own/*.cpp"], allow_empty = True)
    alone = _parts(package, node, "nina_" + package if served else package)
    more = alone + [part for p, n in beside.items() for part in _parts(p, n)]
    checks = [(sh_test, package + "_test", _GENERAL, alone)]
    if "own/%s.cpp" % package in own:
        checks.append((sh_test, package + "_own_test", ":%s_check" % package, more + ([_INTENTS] if intents else [])))
    if "own/%s_page.cpp" % package in own:
        checks.append((sh_test, package + "_page_test", ":%s_page_check" % package, more))
    if "own/%s_probe.cpp" % package in own:
        checks.append((sh_test, package + "_probe_test", ":%s_probe_check" % package, more))
    if served and "own/%s_nina.cpp" % package in own:  # else her side of it is not there yet
        checks.append((sh_binary, package + "_own_with_nina", ":%s_nina_check" % package, more))
    if nina:
        checks.append((sh_binary, package + "_with_nina", _GENERAL, alone))
        if "own/%s_nina.cpp" % package in own:
            checks.append((sh_binary, package + "_own_with_nina", ":%s_nina_check" % package, alone))
    if "own/%s_judge_nina.cpp" % package in own:
        checks.append((sh_binary, package + "_judge_with_nina", ":%s_judge_nina_check" % package, alone + ([] if vehicle else [_VEHICLE])))
    if "own/%s_product_nina.cpp" % package in own:
        checks.append((sh_binary, package + "_product_with_nina", ":%s_product_nina_check" % package, alone))
    if "own/%s_real.cpp" % package in own:
        checks.append((sh_binary, package + "_real", ":%s_real_check" % package, alone))
    for rule, name, check, plugins in checks:
        parts = [check] + _RIG + plugins + ([_VEHICLE] if vehicle else []) + (_SIMULATOR if databroker else [])
        rule(
            name = name,
            testonly = True,
            srcs = [_RUN],
            args = ["$(rootpath %s)" % p for p in parts],
            data = parts + _DATA + (_KEYS if databroker else []),
            # TIPC's names are the namespace's: nothing outside is met.
            **(dict({"size": "medium", "tags": ["block-network", "resources:tipc:1"]}, **({"size": "large", "env": {"DRIVE_SECONDS": "800"}} if name == package + "_page_test" and slow else {})) if rule == sh_test else {})
        )

def home_test(models, nodes):
    """home_test: own/home.cpp with all of these plugins at once.

    Args:
      models: package to its model's name, where that is another.
      nodes: package to the scaffold's name for its node.
    """
    parts = [":home_check"] + _RIG
    for package, node in nodes.items():
        parts = parts + _parts(package, node, models[package] or package)
    parts = parts + [_VEHICLE] + _SIMULATOR
    sh_test(
        name = "home_test",
        testonly = True,
        srcs = [_RUN],
        args = ["$(rootpath %s)" % p for p in parts],
        data = parts + _DATA + _KEYS,
        size = "medium",
        tags = ["block-network", "resources:tipc:1"],
    )
