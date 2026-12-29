"""The car's palettes for one plugin of a repository of its own: what tests/theme holds this tree's plugins to (plugin_look_test.py)."""

load("@rules_python//python:defs.bzl", "py_test")

def plugin_look_test(name, plugin, views, allow):
    """name: no colour written in the plugin's views but those of allow, its own pages none, and live-look.js the one of all.

    Args:
      name: of the test.
      plugin: its name, as its folders have it.
      views: its view_files (plugin.yaml and every QML, JS, CSS and HTML file).
      allow: its colours that are allowed for now, in plugin_colours.allow's form.
    """
    main = Label("//tests/theme:plugin_look_test.py")
    py_test(
        name = name,
        size = "small",
        main = main,
        srcs = [main, Label("//tests/theme:pages.py"), Label("//tests/theme:plugin_colours_test.py")],
        args = ["--plugin=" + plugin, "--allow=$(rootpath %s)" % allow, "$(rootpaths %s)" % views],
        data = [views, allow, Label("//tests/theme:live-look.js")],
    )
