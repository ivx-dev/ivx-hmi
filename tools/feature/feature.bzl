"""A feature is a build output. Regeneration cannot modify authored hooks."""

load("//bazel:qt.bzl", "qt_build")

def _generate(ctx):
    out = ctx.actions.declare_directory(ctx.label.name)
    inputs = ctx.files._inputs
    args = ctx.actions.args()
    extra = []
    if ctx.file.ui:
        args.add("--ui", ctx.file.ui)
        extra.append(ctx.file.ui)
    if ctx.attr.card:
        args.add("--card")
    args.add(ctx.attr.feature_id)
    args.add(ctx.file.descriptor)
    args.add(ctx.file._contract.path)
    args.add(ctx.files._templates[0].dirname)
    args.add(out.path)
    args.add_all(inputs, expand_directories = False)
    ctx.actions.run(
        executable = ctx.executable._tool,
        arguments = [args],
        inputs = [ctx.file.descriptor, ctx.file._contract] + extra + inputs + ctx.files._templates,
        outputs = [out],
        mnemonic = "IvxFeature",
    )
    return DefaultInfo(files = depset([out]), runfiles = ctx.runfiles(files = [out]))

_feature_package = rule(
    implementation = _generate,
    attrs = {
        "feature_id": attr.string(mandatory = True),
        "descriptor": attr.label(allow_single_file = [".json"], mandatory = True),
        "ui": attr.label(allow_single_file = [".json"]),
        "card": attr.bool(),
        "_contract": attr.label(default = "@ivx//sitl:ivxapi_contract", allow_single_file = True),
        "_inputs": attr.label(default = "@ivx//sitl/native:feature_inputs"),
        "_templates": attr.label(default = "//tools/feature:templates"),
        "_tool": attr.label(default = "//tools/feature:generate", executable = True, cfg = "exec"),
    },
)

def ivx_feature(name, descriptor, panel = None, ui = None, card = None, testonly = None):
    """Build one trusted, read-only SITL feature per Bazel package.

    ui: the System UI descriptor (launcher entry, presentations), embedded in the manifest.
    card: authored QML for the feature's Home card, embedded as Card.qml."""
    _feature_package(
        name = "scaffold",
        feature_id = name,
        descriptor = descriptor,
        ui = ui,
        card = card != None,
        testonly = testonly,
        visibility = ["//visibility:public"],
    )
    inputs = [":scaffold", "//framework:headers", "//framework:wire"]
    args = "-DSCAFFOLD=$$top/$(execpath :scaffold) -DWIRE=$$top/$(execpath //framework:wire)"
    if panel:
        inputs.append(panel)
        args += " -DPANEL=$$top/$(execpath %s)" % panel
    if card:
        inputs.append(card)
        args += " -DCARD=$$top/$(execpath %s)" % card
    qt_build(
        name = name,
        testonly = testonly,
        srcs = inputs,
        outs = ["lib" + name + "-app.so", name + "-backend"],
        project = "//framework:CMakeLists.txt",
        args = args,
        visibility = ["//visibility:public"],
    )
