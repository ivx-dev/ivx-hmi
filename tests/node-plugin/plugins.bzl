"""The tests of a plugin that is a node, by its package's name."""

load("@rules_shell//shell:sh_binary.bzl", "sh_binary")
load("@rules_shell//shell:sh_test.bzl", "sh_test")

def _parts(package, node, model = None):
    model = model or package
    return [
        "@%s//:%s.tar" % (package, package.replace("_", "-")),
        "@%s//apps/%sPlugin/main:%s" % (package, node, model),
        "@%s//:config/%s.json" % (package, model),
    ]

# A vehicle's climate behind the Databroker itself, for a plugin with a connection of its own (vehicle/link/simulator.cc).
_SIMULATOR = ["@ivx_hmi//vehicle/link:vehicle-simulator", "@ivx_hmi//vehicle/link:databroker_program", "@ivx_hmi//vehicle/link:testdata/key.pub"]
_KEYS = ["@ivx_hmi//vehicle/link:testdata"]

def node_plugin(package, node, nina = False, beside = {}, vehicle = False, databroker = False, served = False):
    """<package>_test, the general check; and what else there is:

    own/<package>.cpp makes <package>_own_test, and own/<package>_page.cpp <package>_page_test, and own/<package>_probe.cpp <package>_probe_test. With `nina`, <package>_with_nina is the general check
    with her, and own/<package>_nina.cpp makes <package>_own_with_nina: for scripts/with-nina. So does
    own/<package>_judge_nina.cpp <package>_judge_with_nina, with a stand-in judge of its deeds in her core and the
    vehicle's stand-in, which says who sits where; and own/<package>_product_nina.cpp <package>_product_with_nina, with
    her core as a product has it, without a judge. own/<package>_real.cpp makes <package>_real, run by hand: it needs the network.

    Args:
      package: the last word of its Artheia package, and its module's name in MODULE.bazel.
      node: the scaffold's name for it, web_radio's is WebRadio.
      nina: it has a folder nina/.
      beside: package and node of others that run beside it in its own tests.
      served: Nina has its node, and its package is nina_<package>. Without her its stand-in runs (Rig.h), which the
        general check kills; so with her there is only own/<package>_nina.cpp.
      vehicle: it asks the Vehicle Observer, so its stand-in runs too (//vehicle).
      databroker: it reads and sets signals of the vehicle itself, so a simulated one with a Databroker runs too.
    """
    own = native.glob(["own/*.cpp"])
    alone = _parts(package, node, "nina_" + package if served else package)
    more = alone + [part for p, n in beside.items() for part in _parts(p, n)]
    checks = [(sh_test, package + "_test", ":plugin_check", alone)]
    if "own/%s.cpp" % package in own:
        checks.append((sh_test, package + "_own_test", ":%s_check" % package, more))
    if "own/%s_page.cpp" % package in own:
        checks.append((sh_test, package + "_page_test", ":%s_page_check" % package, more))
    if "own/%s_probe.cpp" % package in own:
        checks.append((sh_test, package + "_probe_test", ":%s_probe_check" % package, more))
    if served and "own/%s_nina.cpp" % package in own:  # else her side of it is not there yet
        checks.append((sh_binary, package + "_own_with_nina", ":%s_nina_check" % package, more))
    if nina:
        checks.append((sh_binary, package + "_with_nina", ":plugin_check", alone))
        if "own/%s_nina.cpp" % package in own:
            checks.append((sh_binary, package + "_own_with_nina", ":%s_nina_check" % package, alone))
    if "own/%s_judge_nina.cpp" % package in own:
        checks.append((sh_binary, package + "_judge_with_nina", ":%s_judge_nina_check" % package, alone + ([] if vehicle else ["//vehicle:vehicle-standin"])))
    if "own/%s_product_nina.cpp" % package in own:
        checks.append((sh_binary, package + "_product_with_nina", ":%s_product_nina_check" % package, alone))
    if "own/%s_real.cpp" % package in own:
        checks.append((sh_binary, package + "_real", ":%s_real_check" % package, alone))
    for rule, name, check, plugins in checks:
        parts = [check, "@pero_theia//platform/supervisor/main:supervisor", "//audiod:ivx-audiod-fixture", ":core_host"] + plugins + (["//vehicle:vehicle-standin"] if vehicle else []) + (_SIMULATOR if databroker else [])
        rule(
            name = name,
            testonly = True,
            srcs = ["//tests/plugin:run.sh"],
            args = ["$(rootpath %s)" % p for p in parts],
            data = parts + ["@noble_pipewire//:ROOT", "@noble_pipewire//:runtime", "@roboto_flex//file"] + (_KEYS if databroker else []),
            # TIPC's names are the namespace's: nothing outside is met.
            **({"size": "medium", "tags": ["block-network", "resources:tipc:1"]} if rule == sh_test else {})
        )

def home_test(models, nodes):
    """home_test: own/home.cpp with all of these plugins at once.

    Args:
      models: package to its model's name, where that is another.
      nodes: package to the scaffold's name for its node.
    """
    parts = [":home_check", "@pero_theia//platform/supervisor/main:supervisor", "//audiod:ivx-audiod-fixture", ":core_host"]
    for package, node in nodes.items():
        parts = parts + _parts(package, node, models[package] or package)
    parts = parts + ["//vehicle:vehicle-standin"] + _SIMULATOR
    sh_test(
        name = "home_test",
        testonly = True,
        srcs = ["//tests/plugin:run.sh"],
        args = ["$(rootpath %s)" % p for p in parts],
        data = parts + ["@noble_pipewire//:ROOT", "@noble_pipewire//:runtime", "@roboto_flex//file"] + _KEYS,
        size = "medium",
        tags = ["block-network", "resources:tipc:1"],
    )
