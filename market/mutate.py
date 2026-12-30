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
M, C, F, S, L = "market/Market.cpp", "market/main.cpp", "market/Fetch.cpp", "market/Station.cpp", "market/SignedListing.cpp"
ALL = [
    (C, "any user asks", "(!one || peer.uid != one->pw_uid)", "false"),
    (C, "a request with more in it", "request.size() != (named ? 2 : 1)", "false"),
    (C, "a line without its end", "if (c != '\\n') throw", "if (false) throw"),
    (M, "any name to install", 'QString Market::install(const QString& name) {\n    if (!is(name, Name))', 'QString Market::install(const QString& name) {\n    if (false)'),
    (M, "any name to remove", 'QString Market::remove(const QString& name) {\n    if (!is(name, Name))', 'QString Market::remove(const QString& name) {\n    if (false)'),
    (M, "the last is told for ever", "ago < 120", "true"),
    (M, "another interface", 'interface.isEmpty() || about["interface"] != interface', "false"),
    (M, "another Qt", 'about["qt"] != device.qt', "false"),
    (M, "a need", "!device.facilities.contains(need)", "false"),
    (M, "a system part", "!services.count(need)", "false"),
    (M, "a key that is not known", '!key.startsWith("system.") || !systemKeys().contains(key.mid(7))', "false"),
    (M, "another machine", 'asset["machine"] != (files ? QStringLiteral("any") : device.machine)', "false"),
    (M, "a path for a file", r'!is(its["file"].toString(), "\\A[A-Za-z0-9][A-Za-z0-9._+-]*\\.mender\\z")', "false"),
    (M, "a package of any size", "size > MaxPackage", "false"),
    (M, "one that does not fit in place of an older that does", "fits > had || ", ""),
    (M, "the first version in place of the newest", "|| (fits == had && one.version > best.version)", ""),
    (M, "an older one laid", "best.version <= QVersionNumber::fromString(had.version)", "best.version == QVersionNumber::fromString(had.version)"),
    (M, "another file laid", '|| hash.result().toHex() != its["sha256"].toString().toLatin1()', ""),
    (M, "removed though the car's", 'if (!its.removable) throw Refused(name + " belongs to the car and cannot be removed")', 'if (false) throw Refused(name)'),
    (M, "switched off though the car's", 'if (!its.removable) throw Refused(name + " belongs to the car and cannot be switched off")', 'if (false) throw Refused(name)'),
    (M, "any name to switch", 'bool on) {\n    if (!is(name, Name))', 'bool on) {\n    if (false)'),
    (M, "on for off", 'bundle({on ? "on" : "off", name})', 'bundle({"off", name})'),
    (M, "removed while driving", 'if (!parked()) throw Refused("only while the car is parked");\n        drop(name);', "drop(name);"),
    (M, "installed while driving", 'if (!parked()) throw', 'if (false) throw'),
    (M, "two at once", "if (::flock(lock_, LOCK_EX | LOCK_NB) != 0)", "if (false)"),
    (M, "what it kept stays", "!QDir(kept.filePath()).removeRecursively()", "false"),
    (M, "the package stays", 'QDir(market_.file("get")).removeRecursively();\n        QFile::remove', "QFile::remove"),
    (M, "what the module says is lost", ".section('\\n', -1)", ".section('\\n', 0, 0)"),
    (M, "the module's name before its reason", "said.startsWith(name)", "false"),
    (M, "what was laid is not looked at", 'if (installed(name).version != version) throw', 'if (true) throw'),
    # The depot, and the change-over to it.
    (M, "the listing counts though the depot has answered", "if (depot()) throw;", ""),
    (M, "what the depot says is not kept", 'return QFile::exists(file("depot.json"));', "return false;"),
    (M, "the listing stays when the depot has answered", 'for (const char* old : {"listing.json", "source.json", "source-listing.json"}) QFile::remove(file(old));', ""),
    (M, "what is not offered is", "if (Station::offered(one)) offered.append(one);", "offered.append(one);"),
    (S, "a trial is not offered", '|| asset["state"] == "trial"', ""),
    (S, "any other end means that there is no depot", "default: throw Refused(Silent);", "default: throw NoDepot(Silent);"),
    (S, "a car not signed in has no depot", "case 3: throw Refused(NotSignedIn);", "case 3: throw NoDepot(NotSignedIn);"),
    (S, "no depot is an error", "case 6: throw NoDepot(Silent);", "case 6: throw Refused(Silent);"),
    (S, "404 is an error", "if (is == 404) throw NoDepot(Silent);", ""),
    (S, "an answer of another schema", 'said["schema"] != 1 || ', ""),
    (S, "an answer of another kind", 'said["kind"] != kind || ', ""),
    (S, "an answer without a list", '|| !said["assets"].isArray()', ""),
    (S, "an entry of another schema", 'one["schema"] != 1 || ', ""),
    (S, "an entry of another kind", 'one["kind"] != kind || ', ""),
    (S, "an entry with odd words", 'if (named(one["name"].toString(), one["version"].toString(), one["machine"].toString(), its["file"].toString())) out', "out"),
    (S, "a link for odd words", "if (!named(name, version, machine, file)) throw", "if (false) throw"),
    (S, "a link by any scheme", 'out.url.scheme() != "https" || ', ""),
    (S, "the pinned certificate is not read", 'ca.startsWith("ca ")', "false"),
    (S, "one break and no more", "if (idle == 3 || ++breaks == 20) throw", "if (true) throw"),
    (S, "a file that never comes is asked for again and again", "idle == 3 || ", ""),
    (F, "a load begins anew", 'if (out.size()) request.setRawHeader("Range"', 'if (false) request.setRawHeader("Range"'),
    (F, "more bytes than there should be", "if (size > limit)", "if (false)"),
    (M, "the module is not told what was asked for", "package.fileName(), name, version}", "package.fileName()}"),
    (M, "an older one than the car ever ran", "no(one.version < highest[name],", "no(false,"),
    (M, "not the same again", "one.version < highest[name]", "one.version <= highest[name]"),
    (M, "nothing without the updater's word", "no(one.version < highest[name],", "no(highest[name].isNull() || one.version < highest[name],"),
    (M, "a withdrawn one stays", "drop(name);\n            std::fprintf", "std::fprintf"),
    (M, "taken out though not withdrawn", 'one["state"] != "withdrawn" || ', ""),
    (M, "taken out without the word", 'one["remove"] != true || ', ""),
    (M, "taken out in another version", 'its.version != version || !its.removable || !parked() || !bundle({"mine"}, &mine).isEmpty() ||\n            !mine.split(\'\\n\').contains(("added " + name + " " + version).toUtf8())',
     '!its.removable || !parked() || !bundle({"mine"}, &mine).isEmpty() || !mine.contains(("added " + name).toUtf8())'),
    (M, "taken out for another machine", '(one["machine"] != machine && one["machine"] != "any")', "false"),
    (M, "taken out though the car's", "!its.removable || !parked() ||", "!parked() ||"),
    (M, "taken out while driving", "!parked() || !bundle", "!bundle"),
    (M, "taken out though the car brought it", '!mine.split(\'\\n\').contains(("added " + name', '!mine.contains((name'),
    (M, "a description of any length", ".left(400).simplified().left(199)", ""),
    (M, "a reason of any length", "one.why.simplified().left(199)", "one.why"),
    (M, "a category of any form", r'is(category, "\\A[a-z][a-z0-9-]*(/[a-z][a-z0-9-]*)?\\z")', "true"),
    (M, "a title of any length", "title.size() <= 12", "true"),
    (M, "a list of any length", "if (plugins.size() == MaxTold) break;", ""),
    # The maps, for their own user.
    (C, "the maps' user may ask for plugins", 'options.isSet("assets") ? assets(', 'options.isSet("assets") && request["do"] != "now" ? assets('),
    (C, "a catalogue with more in the request", 'request == QJsonObject{{"do", "catalog"}}', 'request["do"] == "catalog"'),
    (C, "the certificate is not told", 'QString::fromLatin1(link.ca)', "QString()"),
    (C, "what is withdrawn is told to the maps' user", "if (Station::offered(one)) all.append(one);", "all.append(one);"),
    # The signed listing, schema 3 and the one redirect: until every station has a depot.
    (L, "a listing of nobody's", 'if (const auto why = bundle({"listing", artifact.fileName()}, &bytes); !why.isEmpty())',
     'if (const auto why = bundle({"listing", artifact.fileName()}, &bytes); (bytes = bytes.isEmpty() && artifact.open(QIODevice::ReadOnly) ? artifact.readAll().mid(7) : bytes).isEmpty())'),
    (L, "an older listing", "if (now < number()) throw", "if (false) throw"),
    (L, "two of one number", "if (now == number() && next != listing_) throw", "if (false) throw"),
    (L, "no look at what a listing is", 'if (const auto why = problem(next); !why.isEmpty()) throw', 'if (const auto why = problem(next); false) throw'),
    (M, "installed from one out of date", 'if (!depot() && !listing().valid()) throw', 'if (false) throw'),
    (L, "a listing from anywhere", 'if (QUrl(server_).scheme() != scheme_) throw', 'if (false) throw'),
    (L, "a package from anywhere", 'if (from.scheme() != scheme_) throw', 'if (false) throw'),
    (L, "schema 3 is no listing", 'if (listing["schema"] != 2 && listing["schema"] != 3)', 'if (listing["schema"] != 2)'),
    (L, "a url of schema 3 is not read", '(listing_["schema"] == 3 && package.contains("url") ? package["url"]', '(false ? package["url"]'),
    (L, "a url of schema 2 is read", '(listing_["schema"] == 3 && package.contains("url") ? package["url"]', '(package.contains("url") ? package["url"]'),
    (L, "a url by another scheme", "|| url.scheme() != scheme_ ", ""),
    (L, "a listing's hosts are not looked at", 'if (listing["schema"] == 3 && listing.contains("hosts") &&', 'if (false &&'),
    (L, "the listing's hosts are not read", 'listing_["schema"] == 3 ? hosts_ + hosts(listing_["hosts"]) : hosts_', "hosts_"),
    (L, "the car's hosts are not read", 'hosts_ = hosts(says["hosts"]);', ""),
    (F, "a redirect without hosts", 'if (hosts.isEmpty()) throw', 'if (false) throw'),
    (F, "a redirect by any scheme", 'if (to.scheme() != "https") throw', 'if (false) throw'),
    (F, "a redirect to any host", "if (to.host().isEmpty() || !hosts.contains(to.host(), Qt::CaseInsensitive))", "if (to.host().isEmpty())"),
    (F, "a second redirect", 'if (!answer.moved.isEmpty()) throw Refused(name + " is sent on a second time");', ""),
    (F, "a redirect's own bytes are kept", "else if (kept() && out.write(part)", "else if (out.write(part)"),
    # A person: files alone, for every car.
    (M, "a person is of an interface", 'const bool files = !about.contains("interface") && !about.contains("qt");', 'const bool files = false;'),
    (M, "any plugin may be without an interface", 'const bool files = !about.contains("interface") && !about.contains("qt");', 'const bool files = !about.contains("interface");'),
    (M, "any package is a person's", '(files ? QStringLiteral("any") : device.machine)', '(files ? asset["machine"].toString() : device.machine)'),
    (M, "any picture is told", "isAvatar(QByteArray::fromBase64(avatar.toLatin1()))", "true"),
    (M, "no title is told", 'row["title"] = title;', ";"),
    (M, "no picture is told", 'row["avatar"] = avatar;', ";"),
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
