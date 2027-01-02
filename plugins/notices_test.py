#!/usr/bin/env python3
"""What a plugin's package carries of licences and notices (notices.cmake), by a real `cmake --install`."""
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = pathlib.Path(__file__).parent.absolute()  # never resolved: in Bazel's runfiles the files are links
# Bazel names its own CMake.
CMAKE = os.path.abspath(sys.argv.pop(1)) if len(sys.argv) > 1 else shutil.which("cmake")


def write(top, name, text="words\n"):
    (top / name).parent.mkdir(parents=True, exist_ok=True)
    (top / name).write_text(text)


@unittest.skipUnless(CMAKE, "no cmake on this machine")
class Notices(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.top = pathlib.Path(folder.name).resolve()

    def install(self, source, more=""):
        (source / "CMakeLists.txt").write_text(
            "cmake_minimum_required(VERSION 3.20)\nproject(t NONE)\n" + more +
            f"include({HERE}/notices.cmake)\nivx_plugin_notices(${{CMAKE_CURRENT_SOURCE_DIR}} licenses)\n")
        build, stage = self.top / "build", self.top / "stage"
        r = subprocess.run([CMAKE, "-S", source, "-B", build], capture_output=True, text=True)
        if r.returncode:
            return r.stderr
        subprocess.run([CMAKE, "--install", build, "--prefix", stage], check=True, capture_output=True)
        return sorted(str(f.relative_to(stage / "licenses")) for f in stage.rglob("*") if f.is_file())

    def test_the_plugins_own_up_to_its_repositorys_top(self):
        repo = self.top / "repo"
        (repo / ".git").mkdir(parents=True)
        write(repo, "LICENSE")
        write(repo, "NOTICE", "the repository's\n")
        write(repo, "plugins/one/NOTICE", "the plugin's\n")
        write(repo, "plugins/one/THIRD_PARTY_LICENSES.md")
        write(self.top, "LICENSE.outside")  # above the repository: never taken
        got = self.install(repo / "plugins/one")
        self.assertEqual(got, ["LICENSE", "NOTICE", "THIRD_PARTY_LICENSES.md", "ivx-hmi/LICENSE", "ivx-hmi/NOTICE"])
        self.assertEqual((self.top / "stage/licenses/NOTICE").read_text(), "the plugin's\n")

    def test_a_header_only_library_brings_its_text(self):
        write(self.top, "repo/LICENSE")
        got = self.install(self.top / "repo", "set(NLOHMANN_JSON_INCLUDE /usr/include)\n")
        self.assertIn("nlohmann-json.txt", got)

    def test_fetched_sources_bring_their_texts(self):
        write(self.top, "repo/LICENSE")
        write(self.top, "sources/one/license.txt")
        write(self.top, "sources/one/readme.md")
        write(self.top, "sources/two/COPYING")
        more = (f"include({HERE}/notices.cmake)\n"
                f"ivx_plugin_third_party(licenses {self.top}/sources/one {self.top}/sources/two)\n")
        got = self.install(self.top / "repo", more)
        self.assertIn("one/license.txt", got)
        self.assertIn("two/COPYING", got)
        self.assertNotIn("one/readme.md", got)
        write(self.top, "sources/three/readme.md")
        more = f"include({HERE}/notices.cmake)\nivx_plugin_third_party(licenses {self.top}/sources/three)\n"
        self.assertIn("no licence file", " ".join(self.install(self.top / "repo", more).split()))

    def test_without_a_licence_nothing_is_configured(self):
        (self.top / "repo/.git").mkdir(parents=True)
        self.assertIn("a package carries its licence", " ".join(self.install(self.top / "repo").split()))


if __name__ == "__main__":
    unittest.main()
