"""What the image is given for the dials on USB (tree.cmake): that it starts the program this builds, at the model's address, with
the rights and folders that it needs, and that the udev rule makes the folder it waits for."""
import json
import os
import pathlib
import re
import subprocess
import sys
import unittest

CMAKE, FUNCTION, RULE, SOURCE = (os.path.abspath(a) for a in sys.argv[1:])
del sys.argv[1:]
OUT = pathlib.Path(os.environ["TEST_TMPDIR"])


def made(before=""):
    script = OUT / "make.cmake"
    script.write_text(f'{before}\ninclude("{FUNCTION}")\ndials_tree(OUT "{OUT}/out" LIBEXECDIR /usr/libexec)\n')
    r = subprocess.run([CMAKE, "-P", script], capture_output=True, text=True)
    if r.returncode:
        return None, " ".join(r.stderr.split())
    return json.loads((OUT / "out/dials.json").read_text()), (OUT / "out/dials.conf").read_text()


class Tree(unittest.TestCase):
    def test_what_the_supervisor_starts(self):
        tree, folders = made()
        child, = tree["children"]
        self.assertEqual((tree["name"], tree["on_limit"], child["user"]), ("dials", "stop_group", "dials"))  # Theia: a file's user is called like its group
        self.assertNotEqual(tree["name"], child["name"])
        self.assertEqual(child["start_cmd"], ["/usr/libexec/ivx/dials-usb"])
        self.assertEqual(child["address_families"], ["unix", "tipc"])
        self.assertNotIn("logger", child)
        source = pathlib.Path(SOURCE).read_text()
        node, = child["nodes"]
        self.assertIn(f'kNodeName = "{node["name"]}"', source)
        self.assertRegex(source, rf"(?i)kTipcType\s*=\s*{node['tipc_type']}u")
        self.assertIn(f"kTipcInstance = {node['tipc_instance']}u", source)
        # the folder it reads is the one the rule makes, and it waits for it
        links = set(re.findall(r'SYMLINK\+="([^/"]+)/', pathlib.Path(RULE).read_text()))
        self.assertEqual({child["needs_path"], child["env"]["IVX_DIALS_USB_FROM"]}, {f"/dev/{l}" for l in links})
        # and the one it writes is its own
        kept = pathlib.PurePath(child["env"]["IVX_DIALS_USB_KEPT"])
        self.assertIn(f"d {kept.parent} 0750 dials dials -\n", folders)

    def test_its_log(self):
        tree, folders = made('set(IVX_PLUGIN_LOG "/var/log/ivx")\nset(IVX_PLUGIN_LOG_LIMIT ";max=1M;keep=4")')
        self.assertEqual(tree["children"][0]["logger"], "file:/var/log/ivx/dials/dials.log;max=1M;keep=4")
        self.assertIn("d /var/log/ivx/dials 2750 dials theia -\n", folders)
        tree, said = made('set(IVX_PLUGIN_LOG "logs")')
        self.assertIsNone(tree)
        self.assertIn("an absolute folder", said)


if __name__ == "__main__":
    unittest.main()
