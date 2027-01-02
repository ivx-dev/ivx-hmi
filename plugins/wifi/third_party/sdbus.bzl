"""sd-bus (libsystemd) for building the presenter: Ubuntu 24.04 (noble) systemd 255.4-1ubuntu8.19, the headers of
libsystemd-dev and the library of libsystemd0, pinned at the snapshot ivx-hmi takes its noble packages from
(snapshot.ubuntu.com 20261215T000000Z). Each SHA-256 matched apt's signed index (noble-updates InRelease); it is our pin.
On the car it runs with the image's own libsystemd: sd-bus's ABI keeps libsystemd.so.0 compatible."""

SNAPSHOT = "https://snapshot.ubuntu.com/ubuntu/20261215T000000Z/pool/main/s/systemd/"

PACKAGES = [
    ("libsystemd-dev_255.4-1ubuntu8.19_amd64.deb", "26a0db6900ac812628751881a61d669299c4c94ae72249c795878efc80430d06"),
    ("libsystemd0_255.4-1ubuntu8.19_amd64.deb", "341983d7034366a9c2f34c2288805404802f2011032ffcdbcadb3194edbf161e"),
]

def _impl(rctx):
    for name, sha256 in PACKAGES:
        part = "pkg/" + name.split("_")[0]
        rctx.download_and_extract(SNAPSHOT + name, output = part, sha256 = sha256, type = "deb", canonical_id = name)
        data = [e for e in rctx.path(part).readdir() if e.basename.startswith("data.tar")]
        if len(data) != 1:
            fail("sdbus: no data archive in " + name)
        rctx.extract(data[0], output = "root")
    lib = rctx.path("root/usr/lib/x86_64-linux-gnu/libsystemd.so.0")
    if not rctx.path("root/usr/include/systemd/sd-bus.h").exists or not lib.exists:
        fail("sdbus: the packages hold no sd-bus.h or libsystemd.so.0")
    rctx.symlink("root/usr/include/systemd", "include/systemd")
    rctx.symlink(lib.realpath, "lib/libsystemd.so.0")
    rctx.delete("pkg")
    rctx.file("BUILD.bazel", """\
load("@rules_cc//cc:defs.bzl", "cc_import", "cc_library")

cc_import(name = "libsystemd", shared_library = "lib/libsystemd.so.0")

cc_library(
    name = "sdbus",
    hdrs = glob(["include/systemd/*.h"]),
    includes = ["include"],
    deps = [":libsystemd"],
    visibility = ["//visibility:public"],
)
""")

sdbus_noble = repository_rule(implementation = _impl)
