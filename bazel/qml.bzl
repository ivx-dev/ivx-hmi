"""QML files as Qt resources of a library that is not built by CMake."""

load("@rules_cc//cc:defs.bzl", "cc_library")

def qml_resources(name, srcs, prefix, plugin = None):
    """The files under qrc:<prefix>, there while the library that links this is loaded.

    plugin: its plugin.yaml, whose version is the last folder of the prefix (ivx-docs, IVX-HMI-LIVE).

    <name>.rcc has the same, for a test that shows them without the library.
    """
    native.genrule(
        name = name + "_rcc",
        srcs = srcs + ([plugin] if plugin else []),
        outs = [name + ".cpp", name + ".rcc"],
        cmd = """
            set -eu
            top=$$PWD
            out=$(execpath {name}.cpp)
            qrc=$$out.qrc
            {version}
            echo "<RCC><qresource prefix=\\"{prefix}$$v\\">" > $$qrc
            for f in {files}; do
                echo "<file alias=\\"$$(basename $$f)\\">$$top/$$f</file>" >> $$qrc
            done
            echo '</qresource></RCC>' >> $$qrc
            QT_RCC_SOURCE_DATE_OVERRIDE=1 $$(cat $(execpath {qt}))/libexec/rcc --name {name} $$qrc |
                sed "s|$$top/||" > $$out
            QT_RCC_SOURCE_DATE_OVERRIDE=1 $$(cat $(execpath {qt}))/libexec/rcc --binary -o $(execpath {name}.rcc) $$qrc
        """.format(
            prefix = prefix,
            files = " ".join(["$(execpath %s)" % f for f in srcs]),
            version = "v=/$$(sed -n 's/^version: *\"\\{0,1\\}\\([A-Za-z0-9.+_-]*\\).*/\\1/p' $(execpath %s)); [ $$v != / ]" % plugin if plugin else "v=",
            name = name, qt = Label("@qt//:PREFIX")),
        tools = [Label("@qt//:PREFIX")],
        visibility = ["//visibility:public"],
    )
    cc_library(
        name = name,
        srcs = [name + ".cpp"],
        copts = ["-fPIC"],
        visibility = ["//visibility:public"],
        alwayslink = True,
    )
