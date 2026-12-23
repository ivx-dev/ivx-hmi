"""The messages of a Theia node, for a program and for a library that a running program loads."""

load("@rules_cc//cc:defs.bzl", "cc_library")

def node_messages(name, package, proto, options = None, imports = [], deps = []):
    """nanopb's code of system.<package>, and a library of it that brings no runtime.

    Args:
      name: the library.
      package: the last word of the Artheia package.
      proto: its generated .proto, or an artheia_fc target that has it.
      options: the .options beside a .proto.
      imports: the same (`proto`) of the packages it imports.
      deps: the libraries of these packages.
    """
    protoc, plugin = str(Label("@protobuf//:protoc")), str(Label("@nanopb//:protoc-gen-nanopb"))
    path = "system/{0}/{0}".format(package)
    native.genrule(
        name = name + "_pb",
        srcs = [proto] + ([options] if options else []) + imports,
        outs = [path + ".pb.c", path + ".pb.h"],
        cmd = """
            set -eu
            root_of() {{ if [ -d "$$1" ]; then echo "$$1/proto"; else echo "$$(dirname "$$1")/../.."; fi; }}
            root=$$(root_of $(execpath {proto}))
            include=
            for i in {imports}; do include="$$include -I $$(root_of $$i)"; done
            NANOPB_PB2_NO_REBUILD=1 $(execpath {protoc}) -I "$$root" $$include \\
                --plugin=protoc-gen-nanopb=$(execpath {plugin}) \\
                --nanopb_opt=-f"$$root/{path}.options" --nanopb_opt=--library-include-format=quote \\
                --nanopb_out="$$(dirname $(execpath {path}.pb.c))/../.." "$$root/{path}.proto"
        """.format(
            proto = proto,
            path = path,
            protoc = protoc,
            plugin = plugin,
            imports = " ".join(["$(execpath %s)" % i for i in imports]) or "''",
        ).replace("for i in ''", "for i in"),
        tools = [protoc, plugin],
    )
    cc_library(
        name = name,
        srcs = [path + ".pb.c"],
        hdrs = [path + ".pb.h"],
        copts = ["-fPIC"],
        includes = ["."],
        visibility = ["//visibility:public"],
        deps = deps + [Label("@pero_theia//platform/runtime:node_library_headers")],
    )
