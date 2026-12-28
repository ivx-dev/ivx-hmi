"""Every process logs through Theia's logger (the owner, 28 December 2026; #14): in the System UI, IVI Core's nodes and Nina's
view and the audio service no line is written to stderr past log/IvxLog.h (ivx::log::say, or Qt's messages, which its handler takes), and each of
their mains starts it with its node's name. A command-line tool's usage and answer stay on stderr: they are its words to the
person who typed it (ALLOWED)."""
import pathlib
import re
import sys
import unittest

FILES = [pathlib.Path(a) for a in sys.argv[1:]]
WRITES = re.compile(r"std::cerr|std::clog|fprintf\s*\(\s*stderr|fputs\s*\([^;]*stderr|std::fputs\s*\([^;]*stderr")
ALLOWED = {"ivx-plugins.cc"}   # ivi-core/node: the installer's command-line word to IVI Core; its stderr is its answer
STARTS = {"system-ui/main.cpp": "system_ui", "audiod/main.cpp": "audiod", "nina-qt/qt/src/main.cpp": "nina_view", "nina-qt/qt/src/car.cpp": "nina_view"}


def code(line):
    return re.sub(r"//.*", "", line)


class LogThroughTheia(unittest.TestCase):
    def test_the_files_are_given(self):
        self.assertGreater(len(FILES), 40)
        for want in STARTS:
            self.assertTrue(any(str(f).endswith(want) for f in FILES), want)

    def test_nothing_written_to_stderr_past_the_logger(self):
        for f in FILES:
            if f.name in ALLOWED or f.suffix not in (".cc", ".cpp", ".h", ".hh"):
                continue
            for n, line in enumerate(f.read_text().splitlines(), 1):
                if WRITES.search(code(line)) and '"usage:' not in line:
                    self.fail(f"{f}:{n}: written to stderr, not through Theia's logger (log/IvxLog.h: ivx::log::say): {line.strip()}")

    def test_each_main_starts_it_with_its_node_name(self):
        for want, node in STARTS.items():
            text = next(f for f in FILES if str(f).endswith(want)).read_text()
            self.assertIn(f'ivx::log::start("{node}")', text, want)


if __name__ == "__main__":
    unittest.main(argv=sys.argv[:1])
