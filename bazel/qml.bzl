"""QML files as Qt resources of a library that is not built by CMake."""

load("@rules_cc//cc:defs.bzl", "cc_library")

def qml_resources(name, srcs, prefix):
    """The files under qrc:<prefix>, there while the library that links this is loaded.

    <name>.rcc has the same, for a test that shows them without the library.
    """
    native.genrule(
        name = name + "_rcc",
        srcs = srcs,
        outs = [name + ".cpp", name + ".rcc"],
        cmd = """
            set -eu
            top=$$PWD
            out=$(execpath {name}.cpp)
            qrc=$$out.qrc
            echo '<RCC><qresource prefix="{prefix}">' > $$qrc
            for f in $(SRCS); do
                echo "<file alias=\\"$$(basename $$f)\\">$$top/$$f</file>" >> $$qrc
            done
            echo '</qresource></RCC>' >> $$qrc
            QT_RCC_SOURCE_DATE_OVERRIDE=1 $$(cat $(execpath {qt}))/libexec/rcc --name {name} $$qrc |
                sed "s|$$top/||" > $$out
            QT_RCC_SOURCE_DATE_OVERRIDE=1 $$(cat $(execpath {qt}))/libexec/rcc --binary -o $(execpath {name}.rcc) $$qrc
        """.format(prefix = prefix, name = name, qt = Label("@qt//:PREFIX")),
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
