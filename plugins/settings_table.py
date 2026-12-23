"""config/settings.hh of a plugin: the defaults and limits of the message <Node>Settings in its
model, for its process and its view. For plugins/generate.

    message RadioSettings {
        uint32 step = 5 [min:1 max:100]
        float gain = 0.5 [min:0 max:1.5 step:0.1]
        bool loud = true
        RadioUnit unit = "RADIO_CELSIUS"            // an enum of this package; its 0 is no choice
        string place = "Bern" [max_size:48]
        string feed [max_size:200 kind:url]
    }
"""
import re

NUMBERS = {"uint32": (0, 2**32 - 1), "int32": (-(2**31), 2**31 - 1), "float": (-1e9, 1e9), "double": (-1e9, 1e9)}
FIELD = re.compile(r'\s*(\w+)\s+([a-z][a-z0-9_]*)(?:\s*=\s*("[^"\\]*"|[-\w.]+))?(?:\s*\[([^\]]*)\])?')


def table(model, package, node):
    """The header's text, or None when the model has no settings. ValueError says what cannot be one."""
    model = re.sub(r"//.*", "", model)
    message = re.search(rf"\bmessage\s+{node}Settings\s*\{{(.*?)\}}", model, re.S)
    if not message:
        return None
    body, at = message[1].rstrip(), 0
    keys, lines, choices = [], [], []
    while at < len(body):
        m = FIELD.match(body, at)
        if not m or m[1] in ("repeated", "reserved"):
            raise ValueError(f"{node}Settings: cannot be a setting: {body[at:].strip().splitlines()[0]}")
        at = m.end()
        kind, key, default, options = m.groups()
        options = dict(o.split(":", 1) for o in (options or "").split())
        said = (default or "").strip('"')
        if kind in NUMBERS:
            low, high = options.get("min", NUMBERS[kind][0]), options.get("max", NUMBERS[kind][1])
            if not float(low) <= float(default or 0) <= float(high):
                raise ValueError(f"{node}Settings.{key}: the default is outside its limits")
            what = f"Number{{{default or 0}, {low}, {high}, {options.get('step', 0)}}}"
        elif kind == "bool":
            what = f"Toggle{{{default or 'false'}}}"
        elif kind == "string":
            if len(said.encode()) >= int(options.get("max_size", 64)):
                raise ValueError(f"{node}Settings.{key}: the default is longer than the field")
            what = f"Text{{\"{said}\", {'true' if options.get('kind') == 'url' else 'false'}}}"
        else:
            enum = re.search(rf"\benum\s+{kind}\s*\{{(.*?)\}}", model, re.S)
            words = {w: int(n) for w, n in re.findall(r"(\w+)\s*=\s*(\d+)", enum[1])} if enum else {}
            words = {w: n for w, n in words.items() if n}
            if said not in words:
                raise ValueError(f"{node}Settings.{key}: a choice has one of its enum's words as default, in quotes, and not the 0")
            options = ", ".join(f'{{{n}, "{w}"}}' for w, n in words.items())
            choices.append(f"inline constexpr Option {node}_{key}[] = {{{options}}};\n")
            what = f"Choice{{{words[said]}, {node}_{key}, {len(words)}}}"
        keys.append(key)
        lines.append(f'        f("{key}", m.{key}, {what});\n')
    return f"""// Made by plugins/generate from system/{package}/package.art.
// keys: {" ".join(keys)}
#pragma once

#include "SettingsFields.h"
#include "system/{package}/{package}.pb.h"

namespace ivx::plugin {{

{"".join(choices)}template <> struct SettingsOf<system_{package}_{node}Settings> {{
    template <class M, class F> static void each(M& m, F&& f) {{
{"".join(lines)}    }}
}};

}}  // namespace ivx::plugin
"""
