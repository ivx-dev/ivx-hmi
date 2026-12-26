"""The number of the plugins' interface (scripts/plugin-interface): the one written down, and what changes it and what does not."""
import importlib.machinery
import importlib.util
import pathlib
import shutil
import sys
import tempfile

root = pathlib.Path(sys.argv[1]).resolve().parent.parent
loader = importlib.machinery.SourceFileLoader("interface", sys.argv[1])
it = importlib.util.module_from_spec(importlib.util.spec_from_loader("interface", loader))
loader.exec_module(it)

now = it.number(root)
written = (root / "plugins/INTERFACE").read_text().strip()
if now != written:
    sys.exit(f"FAIL the plugins' interface is {now} and plugins/INTERFACE says {written}: every plugin would have to be built again. "
             "Is that meant? Then scripts/plugin-interface --write")


def changed(file, old, new):
    """Whether the number is another when `old` in the file is `new`."""
    with tempfile.TemporaryDirectory() as t:
        t = pathlib.Path(t)
        for name in [*it.WHOLE, it.PAGE, it.CATALOG + "/qmldir", *(p for p in it.parts(root) if p.startswith(it.CATALOG))]:
            (t / name).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(root / name, t / name)
        text = (t / file).read_text()
        assert old in text, (file, old)
        (t / file).write_text(text.replace(old, new, 1))
        return it.number(t) != now


C = it.CATALOG + "/"
PROTO = "plugins/common/proto/system/ivx_plugin/ivx_plugin.proto"
for file, old, new in [
        ("plugins/common/ViewLink.h", "virtual void reached(bool yes) = 0;", "virtual void reached(int yes) = 0;"),
        ("plugins/common/ViewLink.h", "View/2", "View/3"),
        (PROTO, "message ", "message Another { }\nmessage "),
        (it.PAGE, "async call(operation, given = {})", "async call(operation)"),
        (it.PAGE, "    typing = false", "    typed = false"),
        (C + "Row.qml", "property string label", "property var label"),
        (C + "Row.qml", "property string label", "property string label\n    property bool more"),
        (C + "Button.qml", "signal pressed()", "signal pressed(int times)"),
        (C + "qmldir", "Row 1.0 Row.qml\n", "")]:
    assert changed(file, old, new), f"not seen: {file}: {old}"
for file, old, new in [
        ("plugins/common/ViewLink.h", "// What a person did in the view.", "// Something else."),
        (C + "Row.qml", "Look.px(110)", "Look.px(120)"),
        (C + "Row.qml", "// A line of a form", "// property int nothing"),
        (it.PAGE, "    #field = null", "    #place = null"),
        (C + "qmldir", "internal Tap Tap.qml", "internal Tip Tap.qml")]:
    assert not changed(file, old, new), f"no change of the interface: {file}: {old}"
print(f"PASS PI-01 the interface is {now}, as written; what a plugin meets changes it, comments and looks do not")
