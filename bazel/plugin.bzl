"""An installed plugin's folder (IVX-HMI §19), with what Nina reads of it in nina/."""

load("@rules_cc//cc:defs.bzl", "cc_library")

def plugin_folder(name, plugin, package, protos, view = None, nina = [], web = []):
    """<name>.tar with <plugin>/, as it is installed; and :model, what the process says of its messages.

    Nina makes its calls from nina/messages.binpb. The process has the first 16 digits of that file's
    SHA-256 compiled in and says them when it attaches: after an update she sees whether both are one build's.

    Args:
      name: of the archive.
      plugin: its name, as in plugin.yaml.
      package: the last word of its Artheia package.
      view: the library of its view. None: it has none (`served_by: ivi-core`).
      protos: the package's own .proto first, then those that it imports.
      nina: the files of nina/ that are written, or built from the rules, all below nina/.
        Without them the folder has no nina/, and Nina does not take the plugin.
      web: the files of its page, all below web/, where `view.web` stands in plugin.yaml.
    """
    # What a person can set: plugins/generate makes config/settings.hh from the model.
    settings = native.glob(["config/settings.hh"], allow_empty = True)
    if settings:
        cc_library(
            name = "settings",
            hdrs = settings,
            includes = ["config"],
            visibility = ["//visibility:public"],
            deps = ["//proto:platform_protos", str(Label("//plugins/common:settings_fields"))],
        )
    protoc = str(Label("@protobuf//:protoc"))
    options = [p.replace(".proto", ".options") if p.endswith(".proto") else p for p in protos]
    native.genrule(
        name = "messages",
        srcs = protos + options + ["config/operations.proto"],
        outs = ["messages.binpb", "bounds.options", "model.h"],
        cmd = """
            set -eu
            include=
            for f in {protos}; do include="$$include -I $$(dirname $$f)/../.."; done
            $(execpath {protoc}) $$include -I $$(dirname $(execpath config/operations.proto)) --include_imports --descriptor_set_out=$(execpath messages.binpb) system/{package}/{package}.proto operations.proto
            cat {options} | sed '/^#/d;/^ *$$/d' | LC_ALL=C sort > $(execpath bounds.options)
            [ -z "{hers}" ] || sed -n 's/^\\([a-z0-9_.]*\\)[.][A-Z].*/\\1/p' $(execpath bounds.options) | sort -u | while read -r p; do
                grep -aqF "$$p" $(execpath messages.binpb) || {{ echo "{package}: no message has $$p in it: its .proto does not belong in protos" >&2; exit 1; }}
            done
            printf '#pragma once\\nnamespace ivx::plugin {{\\ninline constexpr const char* Model = "%s";\\n}}\\n' \\
                $$(cat $(execpath messages.binpb) $(execpath bounds.options) | sha256sum | cut -c1-16) > $(execpath model.h)
        """.format(
            protoc = protoc,
            package = package,
            hers = "yes" if nina else "",
            protos = " ".join(["$(execpath %s)" % p for p in protos]),
            options = " ".join(["$(execpath %s)" % p for p in options]),
        ),
        tools = [protoc],
    )
    cc_library(
        name = "model",
        hdrs = ["model.h"],
        includes = ["."],
        visibility = ["//visibility:public"],
    )
    keys = str(Label("//bazel:settings_keys.sh"))
    avatar = native.glob(["avatar.webp"], allow_empty = True)  # its small picture (protocol/README.md)
    native.genrule(
        name = name,
        srcs = ["plugin.yaml"] + ([view] if view else []) + ["messages.binpb", "bounds.options", keys] + avatar + settings + nina + web,
        outs = [name + ".tar"],
        cmd = """
            set -eu
            told=$$(sh $(execpath {keys}) $(execpath plugin.yaml))
            has=$$(cat /dev/null {settings} | sed -n 's|^// keys: ||p' | xargs -n1 | LC_ALL=C sort | xargs)
            [ "$$told" = "$$has" ] || {{ echo "{plugin}: plugin.yaml declares the settings [$$told], the model has [$$has]" >&2; exit 1; }}
            dir=$$(mktemp -d); to=$$dir/{plugin}; mkdir -p $$to
            for f in {nina}; do t=/$$f; t=$$to/nina/$${{t##*/nina/}}; mkdir -p $$(dirname $$t); cp -L $$f $$t; done
            for f in {web}; do t=/$$f; t=$$to/web/$${{t##*/web/}}; mkdir -p $$(dirname $$t); cp -L $$f $$t; done
            [ ! -d $$to/nina ] || cp -L $(execpath messages.binpb) $(execpath bounds.options) $$to/nina/
            install -m 0644 $(execpath plugin.yaml) $$to/plugin.yaml
            {avatar}
            {view}
            tar -C $$dir --sort=name --owner=0 --group=0 --mtime=@0 --mode=u+rw,go+r-w -cf $@ {plugin}
            rm -r $$dir
        """.format(keys = keys, plugin = plugin, avatar = "install -m 0644 $(execpath avatar.webp) $$to/avatar.webp" if avatar else "", view = "if readelf -dW $(execpath %s) | grep -q NODELETE && ! grep -q '^  restart: true' $(execpath plugin.yaml); then echo '%s: its view stays in the System UI (nodelete), and plugin.yaml does not say restart: true' >&2; exit 1; fi; v=$$(sed -n 's/^version: *\"\\{0,1\\}\\([A-Za-z0-9.+_-]*\\).*/\\1/p' $(execpath plugin.yaml)); [ -n \"$$v\" ]; install -D -m 0644 $(execpath %s) $$to/view/$$(uname -m)/$$v/$$(basename $(execpath %s))" % (view, plugin, view, view) if view else "", settings = " ".join(["$(execpath %s)" % f for f in settings]), nina = " ".join(["$(execpath %s)" % f for f in nina]), web = " ".join(["$(execpath %s)" % f for f in web])),
        visibility = ["//visibility:public"],
    )
