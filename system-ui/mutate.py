#!/usr/bin/env python3
"""Mutation check for the persona contract's newer lines in the System UI (run by hand, not by CI).

Each entry reverts one rule by a single textual change and expects
//tests/system-ui:system_ui_test to fail. The source is restored afterwards. Never two at once in one checkout, nor
beside another mutation run (use a worktree). Exit 0 when every one is killed.

    python3 system-ui/mutate.py [NAME-PART]

MUTATE_JOBS sets Bazel's --jobs (default 8): a shared machine may ask for fewer. MUTATE_STARTUP gives Bazel's
startup options (for example --output_user_root=DIR), split on spaces.
"""
import os, pathlib, re, subprocess, sys

root = pathlib.Path(__file__).resolve().parent.parent
PC, SH = "system-ui/PersonaComponent.cpp", "system-ui/Shell.h"
TEST = "//tests/system-ui:system_ui_test"
M = [
 # Contract 4: look and daynight, after "speaks 4".
 (PC, "speaks 4 not said", "speaks 3\\nspeaks 4\\n", "speaks 3\\n"),
 (PC, "speaks 4 said before speaks 3", "speaks 2\\nspeaks 3\\nspeaks 4\\n", "speaks 2\\nspeaks 4\\nspeaks 3\\n"),
 (PC, "a look taken before the ready line", 'parts[0] == "look" && ready() &&', 'parts[0] == "look" &&'),
 (PC, "a day or night taken before the ready line", 'parts[0] == "daynight" && ready() &&', 'parts[0] == "daynight" &&'),
 (PC, "a look of another word taken", "ready() && looks.contains(parts[1])", "ready()"),
 (PC, "a look with more words taken", 'parts.size() == 2 && parts[0] == "look"', 'parts.size() >= 2 && parts[0] == "look"'),
 (PC, "a day or night in capitals taken", '(parts[1] == "day" || parts[1] == "night")', '(parts[1].toLower() == "day" || parts[1].toLower() == "night")'),
 (PC, "a day or night of another word taken", '(parts[1] == "day" || parts[1] == "night")', "!parts[1].isEmpty()"),
 (PC, "day told as night", 'parts[1] == "day" ? QStringLiteral("DAY")', 'parts[1] == "night" ? QStringLiteral("DAY")'),
 (PC, "her look not passed on", "            emit looked(parts[1]);\n", ""),
 (SH, "her look not given to the Appearance", "&PersonaComponent::looked, &appearance, &Appearance::choose", "&PersonaComponent::looked, &appearance, &Appearance::changed"),
 (SH, "the car's day or night not given to the Appearance", "&PersonaComponent::daynight, &appearance, &Appearance::sense", "&PersonaComponent::daynight, &appearance, &Appearance::changed"),
]


def main():
    only = sys.argv[1] if len(sys.argv) > 1 else ""
    startup = os.environ.get("MUTATE_STARTUP", "").split()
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
            p = subprocess.run(["nice", "scripts/bazel", *startup, "test", "--lockfile_mode=error",
                                "--jobs=" + os.environ.get("MUTATE_JOBS", "8"), TEST], cwd=root, capture_output=True, text=True)
        finally:
            source.write_text(text)
        said = p.stdout + p.stderr
        if p.returncode == 0 or "FAILED TO BUILD" in said or "did NOT complete" in said:
            print(f"{'SURVIVED' if p.returncode == 0 else 'NOBUILD '}  {name}", flush=True)
            bad += 1
            continue
        log = (root / f"bazel-testlogs/{TEST[2:].replace(':', '/')}/test.log").read_text(errors="replace")
        print(f"killed    {name}: line {', '.join(re.findall(r'Failed at (?:line )?([0-9]+)', log)) or 'none, crashed or timed out'}", flush=True)
    print(f"{run} mutations run, {bad} not killed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
