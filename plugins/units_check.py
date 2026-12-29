#!/usr/bin/env python3
"""A plugin whose process systemd starts (plugin.cmake's UNITS): its units and its plugin.yaml agree, as an image's build of it
would find them (tree.cmake's ivx_plugin_units), and plugin.yaml keeps the families the plugin's own needs (plugin_units_test).

    units_check.py CMAKE TREE.CMAKE NAME MANIFEST UNIT... [--family=F]...
"""
import os
import pathlib
import re
import subprocess
import sys
import tempfile

args = [a for a in sys.argv[1:] if not a.startswith("--family=")]
families = [a.split("=", 1)[1] for a in sys.argv[1:] if a.startswith("--family=")]
cmake, tree, name, manifest, *units = args
if not units:
    sys.exit("FAIL no unit given: a plugin that systemd starts has at least its ivx-NAME.service")
tmp = pathlib.Path(os.environ.get("TEST_TMPDIR") or tempfile.mkdtemp())
script = tmp / "units.cmake"
listed = " ".join(f'"{os.path.abspath(u)}"' for u in units)
script.write_text(f'include("{os.path.abspath(tree)}")\nivx_plugin_units({name} MANIFEST "{os.path.abspath(manifest)}" UNITS {listed})\n')
run = subprocess.run([cmake, "-P", script], capture_output=True, text=True)
said = " ".join(run.stderr.split())
failed = 0
if run.returncode == 0:
    print(f"PASS UN-01 {name}'s {len(units)} units and its plugin.yaml agree, as an image's build finds them")
else:
    print(f"FAIL UN-01 {name}: {said or 'exit %d' % run.returncode}")
    failed = 1
own = re.search(r"^system:\s*\n(?:  .*\n)*?  address_families: \[([a-z, ]*)\]", pathlib.Path(manifest).read_text(), re.M)
has = set(re.split(r"[ ,]+", own.group(1).strip())) - {""} if own else set()
if set(families) <= has:
    print(f"PASS UN-02 plugin.yaml's system.address_families keeps {', '.join(families) or 'what it has'}")
else:
    print(f"FAIL UN-02 plugin.yaml's system.address_families is {sorted(has)}, without {sorted(set(families) - has)}")
    failed = 1
sys.exit(failed)
