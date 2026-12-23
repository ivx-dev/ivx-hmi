"""config/operations.proto of a plugin: its interfaces, one rpc for an operation, and which of them only read.
For plugins/generate. The build puts it into messages.binpb, so Nina has it under the hash that the process says too.

    interface clientServer RadioControl {
        operation Now(in request: RadioNow) returns RadioState          // reads
        operation Play(in request: RadioPlay) returns RadioAnswer
    }

An operation without the mark is a deed: what forgets it is asked too much of a person, and never done unasked.
"""
import re

INTERFACE = re.compile(r"\binterface\s+clientServer\s+(\w+)\s*\{(.*?)\}", re.S)
OPERATION = re.compile(r"operation\s+(\w+)\s*\(\s*in\s+\w+\s*:\s*(\w+)\s*\)\s*returns\s+(\w+)[ \t]*(//[ \t]*reads\b)?")


def services(model, package):
    """The file's text. ValueError says which operation has another form."""
    out = []
    for name, body in INTERFACE.findall(re.sub(r"^[ \t]*//.*", "", model, flags=re.M)):
        said = re.sub(r"//.*", "", body)
        rpcs = OPERATION.findall(body)
        if len(rpcs) != len(re.findall(r"\boperation\b", said)):
            raise ValueError(f"{name}: an operation is `operation Name(in request: Message) returns Message`, in one line")
        out.append(f"\nservice {name} {{\n" + "".join(
            f"    rpc {op}({asked}) returns ({told})" + (" { option idempotency_level = NO_SIDE_EFFECTS; }\n" if reads else ";\n")
            for op, asked, told, reads in rpcs) + "}\n")
    return f"""// Made by plugins/generate from system/{package}/package.art. NO_SIDE_EFFECTS: it only reads.
syntax = "proto3";
package system_{package};

import "system/{package}/{package}.proto";
{"".join(out)}"""
