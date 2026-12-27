#!/usr/bin/env python3
"""The controls of tests/catalog:projection_test (run by hand, not by CI): each entry puts one fault into the catalog's
Projection and expects the test to fail. The source is restored afterwards. Never two at once in one checkout.
Exit 0 when every one is seen. BAZEL names another Bazel than scripts/bazel; JOBS, its jobs (4).

    python3 tests/catalog/mutate.py [NAME-PART]
"""
import os, pathlib, re, subprocess, sys

root = pathlib.Path(__file__).resolve().parents[2]
P = "ivi-core/ProjectionSurface.cpp"
M = [
 (P, "a frame of another generation is shown", "if (generation_ == 0 || generation != qint64(generation_)) return false;", "if (false) return false;"),
 (P, "the old picture stays when the session changes", "    if (shownGeneration_ != g) forget();", ""),
 (P, "it draws in any face, a card's too", 'return (kind.toString() == "full" || kind.toString() == "pane") && !(simple.isValid() && simple.toBool());', "return true;"),
 (P, "a plugin's simple face counts as full", " && !(simple.isValid() && simple.toBool());", ";"),
 (P, "a touch is not scaled to the item", '{"y", qint64(std::lround((at.y() - r.y()) * height() / r.height()))}', '{"y", qint64(std::lround(at.y() - r.y()))}'),
 (P, "a touch counts the ground beside the picture", '{"y", qint64(std::lround((at.y() - r.y()) * height() / r.height()))}', '{"y", qint64(std::lround(at.y() * height() / r.height()))}'),
 (P, "a touch carries no generation", '{"generation", qint64(shownGeneration_)}', '{"generation", 0}'),
 (P, "a second finger takes the first one's pointer", "while (std::any_of(fingers_.begin(), fingers_.end(), [&](const auto& f) { return f.second.pointer == pointer; })) ++pointer;", ""),
 (P, "a closed socket is not tried again for a minute", "tick_.setInterval(250);", "tick_.setInterval(60000);"),
 (P, "a frame's descriptor is kept", "        if (fd >= 0) ::close(fd);\n        ok ?", "        ok ?"),
 (P, "a header that says more than the memory has is believed", "if (length < 0 || offset + size > length) return false;", "if (length < 0) return false;"),
 (P, "the crop is not shown, the whole frame is", "next = QImage(shown, int(cw), int(ch), int(stride), as, unmap, m);",
    "next = QImage(bytesAt, int(width), int(height), int(stride), as, unmap, m);"),
 (P, "a crop beyond the picture is taken", "|| cx + cw > width || cy + ch > height) return false;", ") return false;"),
 (P, "NV12's crop takes the colours of the margin", "bytesAt + stride * height + (cy / 2) * stride + cx,", "bytesAt + stride * height,"),
 (P, "NV12 is read as BGRx", 'const bool nv12 = format == "NV12";', "const bool nv12 = false;"),
]


def main():
    only = sys.argv[1] if len(sys.argv) > 1 else ""
    bazel = os.environ.get("BAZEL", "scripts/bazel").split()
    bad = run = 0
    for path, name, old, new in M:
        if only not in name:
            continue
        source = root / path
        text = source.read_text()
        if text.count(old) != 1:
            print(f"BAD       {name}: pattern found {text.count(old)} times", flush=True)
            bad += 1
            continue
        run += 1
        try:
            source.write_text(text.replace(old, new))
            p = subprocess.run(["nice", *bazel, "test", f"--jobs={os.environ.get('JOBS', '4')}", *os.environ.get("BAZEL_FLAGS", "").split(),
                                "//tests/catalog:projection_test"], cwd=root, capture_output=True, text=True)
        finally:
            source.write_text(text)
        said = p.stdout + p.stderr
        if p.returncode == 0 or "FAILED TO BUILD" in said or "did NOT complete" in said:
            print(f"{'SURVIVED' if p.returncode == 0 else 'NOBUILD '}  {name}", flush=True)
            bad += 1
            continue
        log = (root / "bazel-testlogs/tests/catalog/projection_test/test.log").read_text(errors="replace")
        print(f"killed    {name}: line {', '.join(re.findall(r'Failed at (?:line )?([0-9]+)', log)) or 'none, crashed or timed out'}", flush=True)
    print(f"{run} mutations run, {bad} not killed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
