#!/usr/bin/env python3
"""Mutation check for the audio service's port and its client (run by hand, not by CI).

Each entry reverts one rule by a single textual change and expects its test to
fail. The source is restored afterwards. Never two at once in one checkout, nor
beside another mutation run (use a worktree). Exit 0 when every one is killed.

    python3 audiod/mutate.py [NAME-PART]
"""
import pathlib, re, subprocess, sys

root = pathlib.Path(__file__).resolve().parent.parent
S, P, H, L = "audiod/AudioService.cpp", "audiod/Port.cpp", "system-ui/AudioHost.cpp", "system-ui/AudioLink.cpp"
PORT, UI, IN = "audiod:audio_port", "audiod:audio_service_ui", "system-ui:audio_ui"
M = [
 (S, IN, "the same service epoch every start", "epoch ? epoch : (entropy_.next() >> 12) | 1", "epoch ? epoch : 1"),
 (P, PORT, "an unknown caller served", "    if (!caller) {", "    if (false) {"),
 (P, PORT, "a plugin that is not installed served", "|| !plugins.contains(name)", ""),
 (P, PORT, "any unit whose name contains a host's", "\\\\Anina-plugin@", "nina-plugin@"),
 (P, PORT, "the control given by name", "return Caller{name, false};", 'return Caller{name, name == "system-ui"};'),
 (P, PORT, "the refusal lost with an unread packet", "::recv(fd, unread, sizeof unread, 0) > 0", "false"),
 (P, PORT, "a plugin moves the master volume", "c.caller.control ? control(request) : refused(Reason::Denied)", "control(request)"),
 (P, PORT, "a plugin sees everything", "c.caller.control ? whole(policy.snapshot()) : own(c)", "whole(policy.snapshot())"),
 (P, PORT, "an event before the answer that causes it", "if (c.id == answering_) c.held.push_back(packet);", "if (false) c.held.push_back(packet);"),
 (P, PORT, "leases outlive the connection", "    service_.policy().clientGone(id);\n", ""),
 (P, PORT, "a restarted client beside its old connection", 'drop(id, "replaced");', ""),
 (P, PORT, "a client that does not read kept", '    ::shutdown(c.fd, SHUT_RDWR);\n    QMetaObject::invokeMethod(this, [this, id = c.id] { drop(id, "does not read"); }, Qt::QueuedConnection);\n', ""),
 (P, PORT, "a packet too large read in part", 'if (size > qsizetype(sizeof buffer)) return drop(id, "a packet too large");', ""),
 (P, PORT, "any number taken for a duration", "if (!(d >= 0 && d <= most) || d != double(uint64_t(d))) return std::nullopt;", ""),
 (P, PORT, "a plugin whose role differs may ask", "plugin.reason : unmet(plugin.manifest, platform);", "plugin.reason : QString();"),
 (P, PORT, "one unit for two services", "else if (units.contains(service.unit))", "else if (false)"),
 (P, PORT, "an unknown role taken", "if (role.empty())", "if (false)"),
 (P, UI, "the state not published to the System UI", '        event(c, packet);\n', ""),
 (H, UI, "the lost service's sounds still heard", "    s.streams.clear();\n    s.leases.clear();\n", ""),
 (H, UI, "the lost service not said", '    error_ = "no audio service";\n    auto s', "    auto s"),
 (H, UI, "the binding taken anew from every state", "            binding_ = s.binding;  // the preapproved local control\n        }", "        }\n        binding_ = s.binding;"),
 (L, UI, "no reconnection", "    retry_.start(backoff_);\n", ""),
]


def main():
    only = sys.argv[1] if len(sys.argv) > 1 else ""
    bad = run = 0
    for path, test, name, old, new in M:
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
            p = subprocess.run(["nice", "scripts/bazel", "test", "--lockfile_mode=error", "--jobs=8",
                                f"//tests/{test}_test"], cwd=root, capture_output=True, text=True)
        finally:
            source.write_text(text)
        said = p.stdout + p.stderr
        if p.returncode == 0 or "FAILED TO BUILD" in said or "did NOT complete" in said:
            print(f"{'SURVIVED' if p.returncode == 0 else 'NOBUILD '}  {name}", flush=True)
            bad += 1
            continue
        log = (root / f"bazel-testlogs/tests/{test.replace(':', '/')}_test/test.log").read_text(errors="replace")
        print(f"killed    {name}: line {', '.join(re.findall(r'Failed at (?:line )?([0-9]+)', log)) or 'NONE: look at the log, it may be a crash of the test itself'}", flush=True)
    print(f"{run} mutations run, {bad} not killed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
