"""The file with which a plugin's package tells Theia's supervisor what to start (tree.cmake): what is in it, and what is refused."""
import json
import os
import pathlib
import subprocess
import sys
import unittest

CMAKE, FUNCTION, *MANIFESTS = (os.path.abspath(a) for a in sys.argv[1:])
del sys.argv[1:]
TMP = pathlib.Path(os.environ["TEST_TMPDIR"])


def made(manifest, name="my-radio", package="my_radio", env=(), log=None, limit=""):
    """(the file or None, what CMake said); log, limit: the build's IVX_PLUGIN_LOG and IVX_PLUGIN_LOG_LIMIT"""
    out, script = TMP / f"ivx-{name}.json", TMP / "make.cmake"
    out.unlink(missing_ok=True)
    said = " ".join(f'"{e}"' for e in env)
    given = (f'set(IVX_PLUGIN_LOG "{log}")\nset(IVX_PLUGIN_LOG_LIMIT "{limit}")\n' if log is not None else "")
    script.write_text(given + f'include("{FUNCTION}")\nivx_plugin_tree({name} PACKAGE {package} MANIFEST "{manifest}"\n'
                      f'    LIBEXECDIR /usr/libexec OUT "{out}" ENV {said})\n')
    r = subprocess.run([CMAKE, "-P", script], capture_output=True, text=True)
    return (json.loads(out.read_text()) if r.returncode == 0 else None), " ".join(r.stderr.split())


def checked(manifest, units, name="my-radio"):
    """What CMake said of ivx_plugin_units: "" when the units are as plugin.yaml asks."""
    script = TMP / "units.cmake"
    listed = " ".join(f'"{u}"' for u in units)
    script.write_text(f'include("{FUNCTION}")\nivx_plugin_units({name} MANIFEST "{manifest}" UNITS {listed})\n')
    r = subprocess.run([CMAKE, "-P", script], capture_output=True, text=True)
    return "" if r.returncode == 0 else " ".join(r.stderr.split()) or f"exit {r.returncode}"


def units(text, *bodies, names=()):
    manifest = TMP / "plugin.yaml"
    manifest.write_text(text)
    files = []
    for i, body in enumerate(bodies):
        files.append(TMP / (names[i] if i < len(names) else f"ivx-my-radio-{i}.service"))
        files[-1].write_text(body)
    return checked(manifest, files)


PROGRAM = "[Service]\nExecStart=/usr/libexec/ivx/my-radio/my_radio\n"


def of(text, **more):
    manifest = TMP / "plugin.yaml"
    manifest.write_text(text)
    return made(manifest, **more)


GOOD = "name: my-radio\nid: 7      # the ledger's\nversion: 1.2.0\nsystem:\n  folders: [state]\n  memory_mb: 96\n"


class Tree(unittest.TestCase):
    def test_what_the_supervisor_starts(self):
        tree, _ = of(GOOD, env=["IVX_SOCKET=/run/mpd/socket", "IVX_EMPTY="])
        self.assertEqual(tree, {
            "name": "ivx-my-radio", "version": "1.2.0", "strategy": "one_for_one", "max_restarts": 3, "max_seconds": 5,
            "on_limit": "stop_group",
            "children": [{
                "name": "my_radio", "type": "worker", "user": "ivx-my-radio", "restart": "permanent", "shutdown": 1000,
                "mem_limit_bytes": 1 << 30, "memory_max_bytes": 96 << 20,
                "address_families": ["unix", "inet", "inet6", "tipc"],
                "start_cmd": ["/usr/libexec/ivx/my-radio/my_radio"],
                "nodes": [{"name": "my_radio_plugin", "reporting": True, "tipc_type": "0xD0495301", "tipc_instance": "7"}],
                "env": {"THEIA_CONFIG": "/usr/libexec/ivx/my-radio/my_radio.json", "IVX_SOCKET": "/run/mpd/socket"}}]})

    def test_its_sockets(self):
        """unix, inet, inet6 and tipc always; netlink only when plugin.yaml asks; any other family is refused."""
        tree, _ = of(GOOD)
        self.assertEqual(tree["children"][0]["address_families"], ["unix", "inet", "inet6", "tipc"])
        tree, _ = of(GOOD + "  address_families: [netlink]   # a watch\n")
        self.assertEqual(tree["children"][0]["address_families"], ["unix", "inet", "inet6", "tipc", "netlink"])
        for bad in ("[packet]", "[netlink, can]", "[bluetooth]", "netlink", "[]"):
            with self.subTest(bad=bad):
                tree, said = of(GOOD + f"  address_families: {bad}\n")
                self.assertIsNone(tree)
                self.assertIn("the one address family a plugin may add is netlink", said)

    def test_its_log(self):
        """Off unless the build names the folder of the logs; then Theia's file logger, the limit's words after the path."""
        tree, _ = of(GOOD)
        self.assertNotIn("logger", tree["children"][0], "off by default (the Pi)")
        tree, _ = of(GOOD, log="/var/log/ivx")
        self.assertEqual(tree["children"][0]["logger"], "file:/var/log/ivx/ivx-my-radio/ivx-my-radio.log")
        tree, _ = of(GOOD, log="/var/log/ivx", limit=";max=1M;keep=4")
        self.assertEqual(tree["children"][0]["logger"], "file:/var/log/ivx/ivx-my-radio/ivx-my-radio.log;max=1M;keep=4")
        for log, limit in (("var/log", ""), ("/var/log/IVX", ""), ("/var/log/ivx", "max=1M"), ("/var/log/ivx", ";max=1 M")):
            with self.subTest(log=log, limit=limit):
                tree, said = of(GOOD, log=log, limit=limit)
                self.assertIsNone(tree)
                self.assertIn("IVX_PLUGIN_LOG", said)

    def test_its_log_folder(self):
        """Its own folder, its user's and Theia's group's; never a line for IVX_PLUGIN_LOG, the image's (a link to /data on
        the emulator); nothing without IVX_PLUGIN_LOG."""
        def folder(log):
            script, out = TMP / "folder.cmake", TMP / "folder.txt"
            given = f'set(IVX_PLUGIN_LOG "{log}")\n' if log is not None else ""
            script.write_text(given + f'include("{FUNCTION}")\nivx_plugin_log_folder(lines my-radio)\nfile(WRITE "{out}" "${{lines}}")\n')
            r = subprocess.run([CMAKE, "-P", script], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            return [l for l in out.read_text().splitlines() if not l.startswith("#")]
        self.assertEqual(folder(None), [])
        self.assertEqual(folder("/var/log/ivx"), ["d /var/log/ivx/ivx-my-radio 2750 ivx-my-radio theia -"])

    def test_its_own_units_log(self):
        """A plugin's own unit that starts its program gets the generator's drop-in, those three lines alone (revisor's
        ruling): systemd's folder for the unit's user, Theia's logger in it. None for a unit that only runs systemctl, for
        a .path, without IVX_PLUGIN_LOG; and a plugin's own drop-in is refused as before."""
        def dropin(unit_text, log="/var/log/ivx", limit="", file="ivx-my-radio.service"):
            unit, script, out = TMP / file, TMP / "unitlog.cmake", TMP / "unitlog.txt"
            unit.write_text(unit_text)
            given = f'set(IVX_PLUGIN_LOG "{log}")\nset(IVX_PLUGIN_LOG_LIMIT "{limit}")\n' if log is not None else ""
            script.write_text(given + f'include("{FUNCTION}")\nivx_plugin_unit_log(log my-radio "{unit}")\nfile(WRITE "{out}" "${{log}}")\n')
            r = subprocess.run([CMAKE, "-P", script], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            return out.read_text()
        got = dropin(PROGRAM + "DynamicUser=yes\n", limit=";max=1M;keep=4")
        self.assertEqual(got.splitlines(), ["[Service]", "LogsDirectory=ivx-my-radio", "LogsDirectoryMode=0750",
                                            'Environment="THEIA_LOGGER=file:/var/log/ivx-my-radio/ivx-my-radio.log;max=1M;keep=4"'])
        keys = [l.split("=", 1)[0] for l in got.splitlines() if "=" in l]
        self.assertEqual(keys, ["LogsDirectory", "LogsDirectoryMode", "Environment"], "those three alone")
        self.assertEqual(dropin(PROGRAM, log=None), "", "off by default (the Pi until it has log files)")
        self.assertEqual(dropin("[Service]\nExecStart=/usr/bin/systemctl try-restart ivx-my-radio.service\n"), "", "only systemctl")
        self.assertEqual(dropin("[Path]\nPathChanged=/run/x\n", file="ivx-my-radio.path"), "", "not a service")
        dropins = TMP / "ivx-my-radio.service.d"
        dropins.mkdir(exist_ok=True)
        (dropins / "ivx-log.conf").write_text("[Service]\nRestrictAddressFamilies=\n")
        (TMP / "plugin.yaml").write_text(GOOD)
        self.assertIn("a drop-in", checked(TMP / "plugin.yaml", [dropins / "ivx-log.conf"]), "a plugin's own still refused")

    def test_memory_is_64_when_not_said(self):
        tree, _ = of(GOOD.replace("  memory_mb: 96\n", ""))
        self.assertEqual(tree["children"][0]["memory_max_bytes"], 64 << 20)

    def test_refused(self):
        for old, new, key in (("id: 7", "id: seven", "id"), ("id: 7      # the ledger's\n", "", "id"),
                              ("id: 7", "id: 7\nid: 8", "id"), ("version: 1.2.0", "version: '1'", "version"),
                              ("memory_mb: 96", "memory_mb: much", "memory_mb")):
            with self.subTest(new=new):
                self.assertIn(old, GOOD)
                tree, said = of(GOOD.replace(old, new))
                self.assertIsNone(tree)
                self.assertIn(f"write one line `{key}: NUMBER`", said)
        for env in ('IVX_X=a\\"b', "ivx_x=1", "IVX_X"):
            with self.subTest(env=env):
                tree, said = of(GOOD, env=[env])
                self.assertIsNone(tree)
                self.assertIn("ENV wants NAME=VALUE", said)

    def test_ours(self):
        """Every plugin of the image with a process: Theia refuses two of one address, and a group called like a child."""
        self.assertEqual(len(MANIFESTS), 4)
        addresses, names = set(), set()
        for manifest in MANIFESTS:
            text = pathlib.Path(manifest).read_text()
            name = next(line.split()[1] for line in text.splitlines() if line.startswith("name:"))
            tree, said = made(manifest, name=name, package=name.replace("-", "_"))
            self.assertIsNotNone(tree, said)
            child = tree["children"][0]
            addresses.add(child["nodes"][0]["tipc_instance"])
            watch = name in ("feeds", "weather")  # they ask again at once when the network changes
            self.assertEqual(child["address_families"][4:], ["netlink"] if watch else [], name)
            names |= {tree["name"], child["name"]}
        self.assertEqual((len(addresses), len(names)), (4, 8))


    def test_its_units(self):
        """A unit of the plugin's own that starts a process opens no more than plugin.yaml lets it, and the program's
        unit what plugin.yaml declares (unit_cases.json, which ivx's scripts/check_bundle_units reads too)."""
        cases = json.loads(pathlib.Path(os.environ["UNIT_CASES"]).read_text())["cases"]
        self.assertGreaterEqual(len(cases), 31)
        for case in (c for c in cases if c["cmake"]):
            with self.subTest(unit=case["unit"], netlink=case["netlink"], units=case["units"], file=case["file"]):
                said = units(GOOD + ("  address_families: [netlink]\n" if case["netlink"] else "") + case["units"], case["unit"],
                             names=[case["file"]])
                if case["refused"]:
                    self.assertIn(case["refused"], said)
                else:
                    self.assertEqual(said, "")
        base = "RestrictAddressFamilies=AF_INET AF_INET6 AF_UNIX AF_TIPC\n"
        self.assertIn("the one address family a plugin may add is netlink", units(GOOD + "  address_families: [packet]\n", PROGRAM + base))
        # What system.units names is that unit's alone; a second unit of the same name is not.
        obex = "[Service]\nExecStart=/usr/libexec/ivx/my-radio/obex\nRestrictAddressFamilies=AF_UNIX AF_BLUETOOTH\n"
        bt = "  units:\n    ivx-my-radio-obex.service:\n      address_families: [bluetooth]\n    ivx-my-radio-engine.service:\n      address_families: [netlink]\n"
        self.assertEqual(units(GOOD + bt, PROGRAM + base, obex, names=["ivx-my-radio.service", "ivx-my-radio-obex.service"]), "")
        self.assertIn("ivx-my-radio-engine.service", units(GOOD + bt, obex, names=["ivx-my-radio-engine.service"]))
        # One unit of several is wrong: refused, by its name.
        self.assertIn("ivx-my-radio-1.service", units(GOOD, PROGRAM + base, PROGRAM))
        # A drop-in could set the line again.
        dropin = TMP / "ivx-my-radio.service.d"
        dropin.mkdir(exist_ok=True)
        (dropin / "more.conf").write_text("[Service]\nRestrictAddressFamilies=\n")
        (TMP / "plugin.yaml").write_text(GOOD)
        self.assertIn("a drop-in", checked(TMP / "plugin.yaml", [dropin / "more.conf"]))

    def test_googles_units(self):
        """The Google plugin's units (it starts by systemd, not by the supervisor) and its plugin.yaml agree."""
        manifest, *its = (os.path.abspath(f) for f in os.environ["GOOGLE"].split())
        self.assertEqual(len(its), 3)
        self.assertEqual(checked(manifest, its, name="google"), "")
        self.assertIn("netlink", pathlib.Path(manifest).read_text())


if __name__ == "__main__":
    unittest.main()
