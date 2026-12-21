"""Project a NativeControls snapshot into a Qt feature, using checked gen-fc output."""

import hashlib
import json
from pathlib import Path
import re
import shutil
from string import Template
import sys

from google.protobuf.descriptor_pb2 import FieldDescriptorProto, FileDescriptorSet


def unique(items, description):
    matches = list(items)
    if len(matches) != 1:
        raise ValueError(f"expected exactly one {description}, got {len(matches)}")
    return matches[0]


def projection(spec, graph, model):
    if set(spec) != {"id", "provider", "field", "unit"}:
        raise ValueError("expected id, provider, field and unit")
    for key, pattern in (("id", "[a-z][a-z0-9_]*"), ("provider", "[a-z][a-zA-Z0-9_]*"),
                         ("field", "[a-z][a-z0-9_]*"), ("unit", "[A-Za-z0-9]+")):
        if not isinstance(spec[key], str) or not re.fullmatch(pattern, spec[key]):
            raise ValueError(f"invalid {key}")

    composition = unique((c for c in graph["compositions"] if c["name"] == "NativeControls"),
                         "NativeControls composition")
    provider = spec["provider"]
    node = unique((p["node"] for p in composition["prototypes"] if p["name"] == provider),
                  "service prototype")
    route = unique((c for c in composition["connections"]
                    if c["source"]["prototype"] == "shell"
                    and c["target"]["prototype"] == provider
                    and c["interface"] == "Snapshot"), "Shell snapshot route")
    request, reply = route["messages"]
    reply_type = unique((msg for file in model.file if file.package == graph["package"]
                         for msg in file.message_type if msg.name == reply), "snapshot type")
    field = unique((f for f in reply_type.field if f.name == spec["field"]), "snapshot field")
    if field.type != FieldDescriptorProto.TYPE_UINT32 or field.label == field.LABEL_REPEATED:
        raise ValueError("the panel requires a scalar uint32")
    return dict(spec, node=node, request=request, reply=reply)


KINDS = {"card", "full", "external"}


def presentation_ui(feature, ui, card):
    """The System UI descriptor of a feature (launcher entry and presentations), checked.

    Embedded in the manifest, so Core's discovery checks it with the rest of the identity.
    Presentation IDs are qualified by the feature ID."""
    if not isinstance(ui, dict) or set(ui) - {"name", "icon", "order", "launcher", "mandatory", "presentations"}:
        raise ValueError("ui: expected name, icon, order, launcher, mandatory, presentations")
    if not isinstance(ui.get("name"), str) or not ui["name"].strip():
        raise ValueError("ui: name")
    if not re.fullmatch("[a-z][a-z0-9_-]*", ui.get("icon", "app")):
        raise ValueError("ui: icon")
    if not isinstance(ui.get("order", 100), int):
        raise ValueError("ui: order")
    presentations = []
    for entry in ui.get("presentations", [{"id": "full", "kind": "full"}]):
        if set(entry) - {"id", "kind", "region"} or entry.get("kind") not in KINDS or \
                not re.fullmatch("[a-z][a-z0-9_]*", entry.get("id", "")):
            raise ValueError(f"ui: presentation {entry}")
        if entry["kind"] == "card" and not card:
            raise ValueError("ui: a card presentation needs the card QML")
        presentations.append(dict(entry, id=f"{feature}.{entry['id']}"))
    if len({p["id"] for p in presentations}) != len(presentations):
        raise ValueError("ui: duplicate presentation id")
    return {"name": ui["name"], "icon": ui.get("icon", "app"), "order": ui.get("order", 100),
            "launcher": bool(ui.get("launcher", True)), "mandatory": bool(ui.get("mandatory", False)),
            "presentations": presentations}


def generate(spec, contract, templates, out, inputs, ui=None, card=False):
    graph = json.loads((contract / "graph.json").read_text())
    descriptor = (contract / "model.pb").read_bytes()
    values = projection(spec, graph, FileDescriptorSet.FromString(descriptor))
    if out.exists() and any(out.iterdir()):
        raise FileExistsError(f"refusing to overwrite {out}")
    artifacts = {path.name: path for path in inputs}
    feature = values["id"]
    node = values["node"]
    app = out / f"{feature}-app"
    backend = out / f"{feature}-backend"
    service = out / (values["provider"] + "-service") / "impl"
    for folder in (app, backend, service):
        folder.mkdir(parents=True, exist_ok=True)

    for target in (app / "Plugin.cpp", app / "Panel.qml", backend / "Projection.h",
                   backend / "Stub.cpp", backend / "Wire.h"):
        source = (templates / (target.name + ".in")).read_text()
        target.write_text(Template(source).substitute(values))

    for name in ("pb.h", "pb_encode.h", "pb_decode.h", "ivxapi.pb.h"):
        shutil.copyfile(artifacts[name], backend / name)
    hooks = artifacts["scaffold"] / "apps/NativeControls/impl"
    for suffix in ("_state.hh", "_handlers.cc"):
        name = node + suffix
        shutil.copyfile(hooks / name, service / name)

    manifest = {
        "id": feature,
        "app": f"{feature}-app",
        "backend": f"{feature}-backend",
        "service": values["provider"] + "-service",
        "provider": values["provider"],
        "requires": [f"{node}.Snapshot"],
        "requestedPermissions": [f"{values['provider']}.read"],
        "contractSha256": hashlib.sha256(descriptor).hexdigest(),
        "hostApi": 1,
        "profile": "sitl",
    }
    if ui is not None:
        manifest["ui"] = presentation_ui(feature, ui, card)
    (out / "manifest.json").write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n")


if __name__ == "__main__":
    args = sys.argv[1:]
    ui, card = None, False
    while args[0].startswith("--"):          # --ui FILE, --card
        flag = args.pop(0)
        if flag == "--ui":
            ui = json.loads(Path(args.pop(0)).read_text())
        elif flag == "--card":
            card = True
        else:
            raise SystemExit(f"unknown flag {flag}")
    feature, descriptor, contract, templates, output, *inputs = args
    generate(dict(id=feature, **json.loads(Path(descriptor).read_text())),
             Path(contract), Path(templates), Path(output), list(map(Path, inputs)), ui, card)
