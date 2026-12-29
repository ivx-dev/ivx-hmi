#!/usr/bin/env python3
"""Mutation check for ivx-plugind (run by hand, not by CI): each entry takes one rule away and expects //tests/market to fail. The source
is restored. Never two at once in one checkout. Exit 0 when every mutation is killed.

    python3 market/mutate.py [NAME-PART]

IVX_BAZEL_STARTUP: Bazel's startup options, for a machine whose output root is elsewhere (`--output_user_root=...`).
"""
import os
import pathlib
import subprocess
import sys

root = pathlib.Path(__file__).resolve().parent.parent
M, C, F, B = "market/Market.cpp", "market/main.cpp", "market/Fetch.cpp", "market/CMakeLists.txt"
ALL = [
    (C, "any user asks", "(!one || peer.uid != one->pw_uid)", "false"),
    (C, "a request with more in it", "request.size() != (named ? 2 : 1)", "false"),
    (C, "a line without its end", "if (c != '\\n') throw", "if (false) throw"),
    (M, "any name to install", 'QString Market::install(const QString& name) {\n    if (!is(name, Name))', 'QString Market::install(const QString& name) {\n    if (false)'),
    (M, "any name to remove", 'QString Market::remove(const QString& name) {\n    if (!is(name, Name))', 'QString Market::remove(const QString& name) {\n    if (false)'),
    (M, "a listing of nobody's", 'if (const auto why = bundle({"listing", path}, &bytes); !why.isEmpty())', 'if (const auto why = bundle({"listing", path}, &bytes); (bytes = bytes.isEmpty() ? read(path).mid(7) : bytes).isEmpty())'),
    (M, "an older listing", "if (number < before) throw", "if (false) throw"),
    (M, "two of one number", "if (number == before && next != had) throw", "if (false) throw"),
    (M, "no look at what a listing is", 'if (const auto why = problem(next); !why.isEmpty()) throw', 'if (const auto why = problem(next); false) throw'),
    (M, "installed from one out of date", 'if (!pick.current) throw', 'if (false) throw'),
    (M, "removed by one out of date", 'if (!valid(next)) return', 'if (false) return'),
    (M, "a listing from anywhere", 'if (QUrl(server).scheme() != places_.scheme) throw', 'if (false) throw'),
    (M, "a package from anywhere", 'if (!pick.from.second && from.scheme() != places_.scheme) throw', 'if (false) throw'),
    (M, "the last is told for ever", "ago < 120", "true"),
    (M, "one that is not listed", 'if (!pick.listed) throw', 'if (false) throw'),
    (M, "another interface", 'if (interface.isEmpty() || v["interface"] != interface)', 'if (false)'),
    (M, "another Qt", 'else if (v["qt"] != device.qt)', 'else if (false)'),
    (M, "a need", "!device.facilities.contains(need)", "false"),
    (M, "a system part", "!services.count(need)", "false"),
    (M, "another machine", 'if (p["machine"] != device.machine) continue;', ""),
    (M, "a path for a file", r'!is(one.file, "\\A[A-Za-z0-9][A-Za-z0-9._+-]*\\.mender\\z")', "one.file.isEmpty()"),
    (M, "the first version in place of the newest", "|| one.version > to.version) to = one", ") to = one"),
    (M, "an older one laid", "best.version <= QVersionNumber::fromString(had.version)", "best.version == QVersionNumber::fromString(had.version)"),
    (M, "another file laid", "|| hash != best.sha256) throw", ") throw"),
    (M, "removed though the car's", 'if (!its.removable) throw Refused(name + " belongs to the car and cannot be removed")', 'if (false) throw Refused(name)'),
    (M, "switched off though the car's", 'if (!its.removable) throw Refused(name + " belongs to the car and cannot be switched off")', 'if (false) throw Refused(name)'),
    (M, "any name to switch", 'bool on) {\n    if (!is(name, Name))', 'bool on) {\n    if (false)'),
    (M, "on for off", 'bundle({on ? "on" : "off", name})', 'bundle({"off", name})'),
    (M, "removed while driving", 'if (!parked()) throw Refused("only while the car is parked");\n        drop(name);', "drop(name);"),
    (M, "installed while driving", 'if (!parked()) throw', 'if (false) throw'),
    (M, "vanished while driving", "if (!parked() || ", "if ("),
    (M, "what the car brought vanishes", 'words[0] != "added" || ', ""),
    (M, "nothing vanishes", "drop(its.name);", ""),
    (M, "two at once", "if (::flock(lock_, LOCK_EX | LOCK_NB) != 0)", "if (false)"),
    (M, "what it kept stays", "!QDir(kept.filePath()).removeRecursively()", "false"),
    (M, "the package stays", 'QDir(market_.file("get")).removeRecursively();\n        QFile::remove', "QFile::remove"),
    (M, "what the module says is lost", ".section('\\n', -1)", ".section('\\n', 0, 0)"),
    (M, "the module's name before its reason", "said.startsWith(name)", "false"),
    (M, "what was laid is not looked at", 'if (installed(name).version != version) throw', 'if (true) throw'),
    # Schema 3 and the one redirect.
    (M, "schema 3 is no listing", 'if (listing["schema"] != 2 && listing["schema"] != 3)', 'if (listing["schema"] != 2)'),
    (M, "a url of schema 3 is not read", 'if (urls && p.contains("url"))', 'if (false)'),
    (M, "a url of schema 2 is read", 'if (urls && p.contains("url"))', 'if (p.contains("url"))'),
    (M, "a url by another scheme", "|| one.url.scheme() != places_.scheme ", ""),
    (M, "a listing's hosts are not looked at", 'if (listing["schema"] == 3 && listing.contains("hosts") &&', 'if (false &&'),
    (M, "the listing's hosts are not read", 'if (pick.from.listing["schema"] == 3) to += hosts(pick.from.listing["hosts"]);', ""),
    (M, "the car's hosts are not read", 'auto to = hosts(config["hosts"]);', "QStringList to;"),
    (F, "a redirect without hosts", 'if (hosts.isEmpty()) throw', 'if (false) throw'),
    (F, "a redirect by any scheme", 'if (to.scheme() != "https") throw', 'if (false) throw'),
    (F, "a redirect to any host", "if (to.host().isEmpty() || !hosts.contains(to.host(), Qt::CaseInsensitive))", "if (to.host().isEmpty())"),
    (F, "a second redirect", 'if (!answer.moved.isEmpty()) throw Refused(name + " is sent on a second time");', ""),
    (F, "a redirect's own bytes are kept", "else if (kept() && out.write(part)", "else if (out.write(part)"),
    (F, "a redirect's own bytes are hashed", "if (kept()) hash.addData(part);", "hash.addData(part);"),
    # A person: files alone, for every car.
    (M, "a person is of an interface", 'const bool files = !v.contains("interface") && !v.contains("qt");', 'const bool files = false;'),
    (M, "any plugin may be without an interface", 'const bool files = !v.contains("interface") && !v.contains("qt");', 'const bool files = !v.contains("interface");'),
    (M, "any package is a person's", '(files ? QStringLiteral("any") : device.machine)', '(files ? p["machine"].toString() : device.machine)'),
    (M, "any picture is told", "isAvatar(QByteArray::fromBase64(avatar.toLatin1()))", "true"),
    (M, "no title is told", 'row["title"] = title;', ";"),
    (M, "no picture is told", 'row["avatar"] = avatar;', ";"),
    # The development door.
    (B, "the switch does nothing", "if(IVX_MARKET_DEV_SOURCE)\n    target_compile_definitions", "if(TRUE)\n    target_compile_definitions"),
    (M, "a second marketplace at any address", 'if (!opens(server)) throw', 'if (false) throw'),
    (M, "http:// to any address", '(url.scheme() == "http" && QHostAddress(url.host()).isPrivateUse())', 'url.scheme() == "http"'),
    (M, "http:// to no address", 'QHostAddress(url.host()).isPrivateUse()', "false"),
    (M, "the second marketplace is not read", 'if (const auto its = listing("source-listing.json"); !its.isEmpty()) out.append({its, server, true});', ""),
    (M, "the second marketplace is not asked", "if (!second.isEmpty()) look(", "if (false) look("),
    (M, "the first marketplace's version and not the higher", "(out.offer.version.isNull() || best.version > out.offer.version)", "out.offer.version.isNull()"),
    (M, "what only the second has vanishes", "std::any_of(taken.begin(), taken.end(), [&](const QJsonObject& next) { return !entry(next, words.value(1)).isEmpty(); })",
     "!entry(taken.value(0), words.value(1)).isEmpty()"),
    (M, "a second marketplace stays when it is removed", 'if (!QFile::remove(file("source.json"))', "if (!true"),
    (M, "the door is not told while nobody is in it", 'out["source"] = QJsonObject{{"server", server},', 'if (!server.isEmpty()) out["source"] = QJsonObject{{"server", server},'),
    (M, "another address keeps the listing's number", 'if (object(file("source.json"))["server"] != server) QFile::remove(file("source-listing.json"));', ""),
]

part = sys.argv[1] if len(sys.argv) > 1 else ""
left = ran = 0
for file, name, old, new in ALL:
    if part not in name:
        continue
    path = root / file
    text = path.read_text()
    if old not in text:
        sys.exit(f"stale: {name}")
    try:
        path.write_text(text.replace(old, new))
        did = subprocess.run([root / "scripts/bazel", *os.environ.get("IVX_BAZEL_STARTUP", "").split(), "test", "--lockfile_mode=error", "--jobs=4", "//tests/market:market_test"], cwd=root, capture_output=True, text=True)
    finally:
        path.write_text(text)
    ran += 1
    said = "killed" if did.returncode == 3 else "NOT KILLED" if did.returncode == 0 else "DOES NOT BUILD"
    left += did.returncode != 3
    print(f"{said:14} {name}", flush=True)
print(f"{ran} mutations run, {left} not killed")
sys.exit(bool(left or not ran))
