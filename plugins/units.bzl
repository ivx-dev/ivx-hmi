"""A plugin whose process systemd starts (plugin.cmake's UNITS), in this tree or in a repository of its own: units_check.py."""

load("@rules_python//python:defs.bzl", "py_test")

def plugin_units_test(name, plugin, manifest, units, families = []):
    """name: its units and plugin.yaml agree as an image's build finds them (tree.cmake), and plugin.yaml keeps families.

    Args:
      name: of the test.
      plugin: its name, as ivx_plugin's.
      manifest: its plugin.yaml.
      units: every unit of UNITS, as the image installs them.
      families: what its system.address_families must keep (its own program needs them).
    """
    main = Label("//plugins:units_check.py")
    cmake = Label("@cmake//:bin/cmake")
    tree = Label("//plugins:tree.cmake")
    py_test(
        name = name,
        size = "small",
        main = main,
        srcs = [main],
        args = ["$(rootpath %s)" % cmake, "$(rootpath %s)" % tree, plugin, "$(rootpath %s)" % manifest] +
               ["$(rootpath %s)" % u for u in units] + ["--family=" + f for f in families],
        data = [cmake, Label("@cmake//:all"), tree, manifest] + units,
    )
