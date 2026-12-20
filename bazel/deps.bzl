"""Pinned inputs of the native HMI build: Qt, the libraries Qt links against,
CMake and Ninja.

Every download is checked against a SHA-256 kept in this repository. Qt's
CMake integration needs Qt's own tools and config packages, so the HMI is built
by CMake behind a Bazel target (IVX-IMP M0-AC02); the compiler is the one
Bazel resolves, the pinned AGL 22.0.1 toolchain from ivx-toolchain.
"""

load(":qt_archives.bzl", "QT_ARCHIVES", "QT_VERSION")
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
package(default_visibility = ["//visibility:public"])

# The prefix is passed to CMake by absolute path (see //bazel:cmake.bzl); this
# marker makes the repository a build input.
exports_files(["PREFIX"])
""")
    rctx.file("PREFIX", str(rctx.path("qt")) + "\n")

qt_sdk = repository_rule(implementation = _qt_impl)

def _sysroot_impl(rctx):
    for url, sha256 in PACKAGES:
        name = url.rsplit("/", 1)[1]
        rctx.download_and_extract(url = url, sha256 = sha256, type = "deb", output = "pkg/" + name)
        data = [e for e in rctx.path("pkg/" + name).readdir() if e.basename.startswith("data.tar")]
        if len(data) != 1:
            fail("{}: expected one data.tar".format(name))
        rctx.extract(archive = data[0], output = "root")
        rctx.delete("pkg/" + name)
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
    return mctx.extension_metadata(reproducible = True)

hmi_deps = module_extension(implementation = _hmi_deps_impl)
