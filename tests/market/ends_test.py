"""market/ends.py: 31 days are enough, 30 are not; what cannot be read is never taken for good."""
import datetime
import io
import json
import os
import pathlib
import subprocess
import sys
import tarfile
import unittest

ENDS = pathlib.Path(__file__).resolve().parents[2] / "market/ends.py"
TMP = pathlib.Path(os.environ.get("TEST_TMPDIR", "/tmp"))


def packed(name, data, mode):
    out = io.BytesIO()
    with tarfile.open(fileobj=out, mode=mode) as t:
        one = tarfile.TarInfo(name)
        one.size = len(data)
        t.addfile(one, io.BytesIO(data))
    return out.getvalue()


def run(days=None, raw=None, *more):
    if raw is None:
        day = datetime.datetime.now(datetime.timezone.utc).date() + datetime.timedelta(days=days)
        text = json.dumps({"schema": 2, "number": 7, "valid_until": str(day), "plugins": []}).encode()
        raw = packed("data/0000.tar.gz", packed("marketplace.json", text, "w:gz"), "w")
    file = TMP / "listing.mender"
    file.write_bytes(raw)
    got = subprocess.run([sys.executable, ENDS, *more, file], capture_output=True, text=True)
    return got.returncode, got.stdout + got.stderr


class Ends(unittest.TestCase):
    def test_days(self):
        self.assertEqual([run(d)[0] for d in (365, 31, 30, 29, 0, -1)], [0, 0, 1, 1, 1, 1])
        self.assertIn("in 29 days: sign a new one", run(29)[1])
        self.assertIn("ended on", run(-1)[1])

    def test_within(self):
        self.assertEqual([run(d, None, "--within", "60")[0] for d in (61, 60)], [0, 1])

    def test_not_to_be_read(self):
        for raw in (b"", b"404: Not Found", packed("other", b"x", "w"), packed("data/0000.tar.gz", packed("marketplace.json", b"{}", "w:gz"), "w")):
            code, said = run(raw=raw)
            self.assertEqual(code, 1)
            self.assertIn("cannot be read", said)


if __name__ == "__main__":
    unittest.main()
