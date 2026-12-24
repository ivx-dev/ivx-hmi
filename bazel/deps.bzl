"""Pinned inputs of the native HMI build: Qt, the libraries Qt links against,
CMake and Ninja.

Every download is checked against a SHA-256 kept in this repository. Qt's
CMake integration needs Qt's own tools and config packages, so the HMI is built
by CMake behind a Bazel target (IVX-IMP M0-AC02); the compiler is the one
Bazel resolves, the pinned AGL 22.0.1 toolchain from ivx-toolchain.
"""

load(":qt_archives.bzl", "QT_ARCHIVES", "QT_VERSION")
load(":grpc_packages.bzl", GRPC_PACKAGES = "PACKAGES")
load(":pipewire_packages.bzl", PIPEWIRE_PACKAGES = "PACKAGES", PIPEWIRE_SNAPSHOT = "SNAPSHOT")
load(":sysroot_packages.bzl", "PACKAGES", "SNAPSHOT")

def _qt_impl(rctx):
    for url, sha256 in QT_ARCHIVES:
        rctx.download_and_extract(url = url, sha256 = sha256, type = "7z", output = "qt")
    # The installer moves the ICU libraries into lib/, next to libQt6Core.
    for entry in rctx.path("qt").readdir():
        if entry.basename.startswith("libicu"):
            rctx.execute(["mv", str(entry), str(rctx.path("qt/lib"))])
    # Bazel's 7z extractor writes a symlink as a small file holding the link
    # target (libQt6Core.so.6 -> "libQt6Core.so.6.12.0"). Restore the links,
    # only where the whole content names an existing file in the same directory.
    small = rctx.execute(["find", str(rctx.path("qt")), "-type", "f", "-size", "-256c"])
    restored = 0
    for path in small.stdout.splitlines():
        target = rctx.read(path)
        if not target or "/" in target or "\n" in target or "\0" in target:
            continue
        sibling = path.rsplit("/", 1)[0] + "/" + target
        if target != path.rsplit("/", 1)[1] and rctx.path(sibling).exists:
            rctx.delete(path)
            rctx.symlink(sibling, path)  # a relative target would resolve from the repo root
            restored += 1
    if restored == 0:
        fail("Qt: no symlinks restored; the extractor's behaviour changed")

    # 7z archives carry no Unix modes through Bazel's extractor; Qt's build tools
    # (moc, rcc, qmlimportscanner, qmlcachegen, ...) must be executable.
    for tools in ["qt/bin", "qt/libexec"]:
        result = rctx.execute(["chmod", "-R", "a+x", str(rctx.path(tools))])
        if result.return_code:
            fail("Qt: chmod {} failed: {}".format(tools, result.stderr))
    if not rctx.path("qt/lib/libQt6Quick.so.6").exists:
        fail("Qt {}: libQt6Quick missing after extraction".format(QT_VERSION))
    rctx.file("BUILD.bazel", """\
load("@rules_cc//cc:defs.bzl", "cc_import", "cc_library")

package(default_visibility = ["//visibility:public"])

# Qt Core for what Bazel compiles itself: a plugin's view node. No moc here.
cc_import(
    name = "libQt6Core",
    shared_library = "qt/lib/libQt6Core.so.6",
)

cc_library(
    name = "core",
    hdrs = glob(["qt/include/QtCore/**"]),
    includes = ["qt/include", "qt/include/QtCore"],
    deps = [":libQt6Core"],
)

# The prefix is passed to CMake by absolute path (see //bazel:cmake.bzl); this
# marker makes the repository a build input.
exports_files(["PREFIX"])
""")
    rctx.file("PREFIX", str(rctx.path("qt")) + "\n")

qt_sdk = repository_rule(implementation = _qt_impl)

def _extract_debs(rctx, packages):
    for url, sha256 in packages:
        name = url.rsplit("/", 1)[1]
        # The snapshot has every version for good, and answers 503 now and then; the archive has the newest.
        urls = [url, "http://archive.ubuntu.com/ubuntu/pool/" + url.split("/pool/", 1)[1]]
        rctx.download_and_extract(url = urls, sha256 = sha256, type = "deb", output = "pkg/" + name)
        data = [e for e in rctx.path("pkg/" + name).readdir() if e.basename.startswith("data.tar")]
        if len(data) != 1:
            fail("{}: expected one data.tar".format(name))
        rctx.extract(archive = data[0], output = "root")
        rctx.delete("pkg/" + name)

# PipeWire for AUD's PipeWire backend (bazel/pipewire_packages.bzl): headers and
# the client library to build it; the daemon, its modules and SPA plugins to run
# a private graph with a null sink in the host test. Other libraries the daemon
# loads come from the Qt sysroot.
def _pipewire_impl(rctx):
    _extract_debs(rctx, PIPEWIRE_PACKAGES)
    lib = "root/usr/lib/x86_64-linux-gnu/"
    for f in [lib + "libpipewire-0.3.so.0", "root/usr/bin/pipewire", lib + "pipewire-0.3/libpipewire-module-adapter.so",
              lib + "spa-0.2/support/libspa-support.so", "root/usr/include/pipewire-0.3/pipewire/pipewire.h"]:
        if not rctx.path(f).exists:
            fail("pipewire: {} missing".format(f))
    rctx.file("BUILD.bazel", """\
load("@rules_cc//cc:defs.bzl", "cc_import", "cc_library")

package(default_visibility = ["//visibility:public"])

cc_import(
    name = "libpipewire",
    shared_library = "root/usr/lib/x86_64-linux-gnu/libpipewire-0.3.so.0",
)

cc_library(
    name = "pipewire",
    hdrs = glob(["root/usr/include/pipewire-0.3/**/*.h", "root/usr/include/spa-0.2/**/*.h"]),
    includes = ["root/usr/include/pipewire-0.3", "root/usr/include/spa-0.2"],
    deps = [":libpipewire"],
)

# The daemon and everything it loads, for tests.
filegroup(
    name = "runtime",
    srcs = glob([
        "root/usr/bin/pipewire",
        "root/usr/lib/x86_64-linux-gnu/*.so*",
        "root/usr/lib/x86_64-linux-gnu/pipewire-0.3/**",
        "root/usr/lib/x86_64-linux-gnu/spa-0.2/**",
    ]),
)

exports_files(["ROOT"])
""")
    rctx.file("ROOT", "noble@{} {}\n".format(PIPEWIRE_SNAPSHOT, rctx.path("root")))

noble_pipewire = repository_rule(implementation = _pipewire_impl)

# libyaml (MIT) for Core's plugin manifests, from the same snapshot. The hash of
# the package was checked against apt's signed index. Linked statically here; the
# image has its own.
def _yaml_impl(rctx):
    _extract_debs(rctx, [(
        "https://snapshot.ubuntu.com/ubuntu/20261215T000000Z/pool/main/liby/libyaml/libyaml-dev_0.2.5-1build1_amd64.deb",
        "3df9f1cb482eb008460fb8950bb86df1f0d691230dc9174483ca313f80d424c8",
    )])
    if not rctx.path("root/usr/lib/x86_64-linux-gnu/libyaml.a").exists:
        fail("libyaml.a missing")
    rctx.file("BUILD.bazel", 'exports_files(["ROOT"], visibility = ["//visibility:public"])\n')
    rctx.file("ROOT", "noble@20261215T000000Z {}\n".format(rctx.path("root")))

noble_yaml = repository_rule(implementation = _yaml_impl)

# gRPC for the Vehicle Observer's connection (//vehicle/broker), tools/resolve_grpc.sh: static libraries, and protoc
# with its plugin, run with their own C library so that the host's does not matter. The image has its own of all this.
def _grpc_impl(rctx):
    _extract_debs(rctx, GRPC_PACKAGES)
    lib = str(rctx.path("root/usr/lib/x86_64-linux-gnu"))
    for name in ["protoc", "grpc_cpp_plugin"]:
        rctx.file(name, '#!/bin/sh\nexec {lib}/ld-linux-x86-64.so.2 --library-path {lib} {bin} "$@"{more}\n'.format(
            lib = lib,
            bin = rctx.path("root/usr/bin/" + name),
            more = " -I{}".format(rctx.path("root/usr/include")) if name == "protoc" else "",
        ), executable = True)
    rctx.file("BUILD.bazel", """\
load("@rules_cc//cc:defs.bzl", "cc_library")

package(default_visibility = ["//visibility:public"])

exports_files(["protoc", "grpc_cpp_plugin"])

LIB = "root/usr/lib/x86_64-linux-gnu/lib%s.a"

LIBS = [LIB % n for n in ["grpc++", "grpc", "gpr", "address_sorting", "upb", "protobuf", "re2", "cares_static", "ssl", "crypto", "z"]] + glob([LIB % "absl_*"])

cc_library(
    name = "grpc++",
    hdrs = glob(["root/usr/include/%s/**" % d for d in ["google", "grpc", "grpcpp", "absl"]]),
    additional_linker_inputs = LIBS,
    includes = ["root/usr/include"],
    linkopts = ["-Wl,--start-group"] + ["$(execpath %s)" % l for l in LIBS] + ["-Wl,--end-group", "-lpthread", "-ldl"],
)
""")

noble_grpc = repository_rule(implementation = _grpc_impl)

# The KUKSA Databroker itself, of the version that the image has: for tests.
def _databroker_impl(rctx):
    rctx.download_and_extract(
        url = "https://github.com/eclipse-kuksa/kuksa-databroker/releases/download/0.7.1/databroker-amd64-0.7.1.tar.gz",
        sha256 = "bfad889720a21e2823542e66a3bfab7140dcadcf8a760600507c3e762ca68b92",
    )
    rctx.file("BUILD.bazel", 'exports_files(["databroker"], visibility = ["//visibility:public"])\n')

kuksa_databroker = repository_rule(implementation = _databroker_impl)

def _sysroot_impl(rctx):
    _extract_debs(rctx, PACKAGES)
    for lib in ["libOpenGL.so", "libGLX.so", "libX11.so.6", "libglib-2.0.so.0", "libfontconfig.so.1"]:
        if not rctx.path("root/usr/lib/x86_64-linux-gnu/" + lib).exists:
            fail("sysroot: {} missing".format(lib))
    rctx.file("BUILD.bazel", """\
package(default_visibility = ["//visibility:public"])

exports_files(["ROOT"])
""")
    rctx.file("ROOT", "noble@{} {}\n".format(SNAPSHOT, rctx.path("root")))

ubuntu_sysroot = repository_rule(implementation = _sysroot_impl)

def _hmi_deps_impl(mctx):
    qt_sdk(name = "qt")
    ubuntu_sysroot(name = "noble_sysroot")
    noble_pipewire(name = "noble_pipewire")
    noble_yaml(name = "noble_yaml")
    noble_grpc(name = "noble_grpc")
    kuksa_databroker(name = "kuksa_databroker")
    return mctx.extension_metadata(reproducible = True)

hmi_deps = module_extension(implementation = _hmi_deps_impl)
