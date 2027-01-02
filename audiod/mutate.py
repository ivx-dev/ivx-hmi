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
N, A = "audiod/NodePort.cpp", "audiod/node/AudioNode.cc"
NODE, PORT, UI, IN = "audiod:audio_node", "audiod:audio_port", "audiod:audio_service_ui", "system-ui:audio_ui"
MAN = "plugin:manifest"
M = [
 (S, IN, "the same service epoch every start", "epoch ? epoch : (entropy_.next() >> 12) | 1", "epoch ? epoch : 1"),
 (P, PORT, "an unknown caller served", "    if (!caller) {", "    if (false) {"),
 (P, PORT, "a plugin that is not installed served", "|| !plugins.contains(name)", ""),
 (P, PORT, "any unit whose name contains a host's", "\\\\A(?:nina-plugin@", "(?:nina-plugin@"),
 (P, PORT, "any user whose name is a plugin's", "|user:ivx-(.+))", "|user:(?:ivx-)?(.+))"),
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
 ("ivi-core/Plugin.cpp", PORT, "a plugin with Nina's voice", "if (roles.contains(Assistant)) return", "if (false) return"),
 ("ivi-core/Plugin.cpp", MAN, "a part's socket required", 's.contains("socket") ? string(s, "socket", "", "(unix:///|tcp://)[^\\\\s]+") : QString()', 'string(s, "socket", "", "(unix:///|tcp://)[^\\\\s]+")'),
 ("ivi-core/Plugin.cpp", MAN, "a plugin that is no node asks for a part without a socket", "s->second.unit != Pages && !plugin.id)", "s->second.unit != Pages && false)"),
 ("ivi-core/Plugin.cpp", MAN, "a node asks for no part without a socket", "s->second.unit != Pages && !plugin.id)", "s->second.unit != Pages)"),
 ("ivi-core/Plugin.cpp", MAN, "the pages' sound asked only by a node", "s->second.socket.isEmpty() && s->second.unit != Pages && !plugin.id", "s->second.socket.isEmpty() && !plugin.id"),
 (P, PORT, "Nina may not ask", "e.clients.insert(Nina);", "(void)e;"),
 (P, PORT, "one unit for two services", "else if (units.contains(service.unit))", "else if (false)"),
 (P, PORT, "an unknown role taken", "if (policyRole(role).empty()) unknown = role;", "if (false) unknown = role;"),
 # a part with several roles (IVX-IMP-003): one part a role, told apart by media.role
 (P, PORT, "a part's roles not told apart", "policyRole(role), {}, role.toStdString()};", "policyRole(role), {}, {}};"),
 (P, PORT, "a plugin not let speak for a role of its part", "                    s->second.clients.insert(plugin.manifest.name.toStdString());\n        }", "                    (void)s;\n        }"),
 (P, PORT, "a socket request's role dropped", 'const auto name = request["role"].isUndefined() ?', 'const auto name = true ?'),
 (P, PORT, "a part's only role, named, not known", "if (only != config.services.end() && publicRole(only->second.role) == role) return part;", "if (false) return part;"),
 (N, NODE, "a node ask's role taken for the part's only one", "    if (ask.role.empty()) return ask.service;", "    return ask.service;"),
 (A, NODE, "a node ask's role not read", "    ask.service = m.service;\n    ask.role = m.role;\n    ask.duration = m.duration_ms;", "    ask.service = m.service;\n    ask.duration = m.duration_ms;"),
 (S, NODE, "an undeclared role not said", "if (const auto role = host.policy_.undeclared(s))", "if (const auto role = std::optional<std::string>())"),
 ("ivi-core/Plugin.cpp", MAN, "role and roles both taken", 'if (audio.contains("role") == audio.contains("roles")) throw', "if (false) throw"),
 ("ivi-core/Plugin.cpp", MAN, "Assistant beside another role", "if (out.size() > 1 && out.contains(Assistant)) throw", "if (false) throw"),
 ("ivi-core/Plugin.cpp", MAN, "a part's roles compared in order", "        asked.sort();\n        has.sort();\n", ""),
 # the port for plugins that are nodes
 (P, NODE, "a taken id given twice", "id && !out.ids.emplace(id, plugin.manifest.name).second", "id && (out.ids[id] = plugin.manifest.name, false)"),
 (N, NODE, "an id nobody has served", "if (!plugins_.count(ask.plugin)) return refused(Reason::UnknownApp);", ""),
 (N, NODE, "a process without a start served", "if (ask.start.empty()) return refused(Reason::InvalidValue);", ""),
 (N, NODE, "a mode that is none taken", "if (!ask.mode || ask.duration > LongestTransient)", "if (ask.duration > LongestTransient)"),
 (N, NODE, "any duration taken", "if (!ask.mode || ask.duration > LongestTransient)", "if (!ask.mode)"),
 (N, NODE, "an intent that is none taken", "ask.intent ? policy.reportIntent(client, stream->second.stream, *ask.intent) : Reason::InvalidValue", "policy.reportIntent(client, stream->second.stream, ask.intent.value_or(Intent::Playing))"),
 (N, NODE, "a call's phase from any part", 'its->second.role != "call" ||', ""),
 (N, NODE, "a late call phase counted", "if (ask.revision <= c.revision) return refused(Reason::Superseded);", ""),
 (N, NODE, "a call's phase outlives its teller", "    phases();                            // and", "    // and"),
 (N, NODE, "a call's phase not told to who decides about hearing", "    capture_->capture().call(top, id, told);\n", ""),
 (N, NODE, "leases outlive the plugin's process", 'if (it != clients_.end()) drop(plugin, "its address has gone");', ""),
 (N, NODE, "leases outlive the client", "    service_.policy().clientGone(c.id);\n", ""),
 (N, NODE, "a restarted plugin taken for the old one", "it->second.start != ask.start", "false"),
 (N, NODE, "the old process's end taken for the new one's", "        before_.insert(ask.plugin);\n", ""),
 (N, NODE, "the new process not told what the old one was", "if (c.last) c.teller->tell(*c.last);", ""),
 (N, NODE, "still connected to the old process", "leave(std::exchange(c.teller, teller(c)));", ""),
 (N, NODE, "a plugin that cannot be told keeps its turn", 'lost->second.telling == serial) drop(plugin, "cannot be told");', "lost->second.telling == serial) {}"),
 (N, NODE, "a question answered long after", "if (!q->taken.exchange(true)) q->answer.set_value(answer(ask));", "q->taken = true; q->answer.set_value(answer(ask));"),
 (N, NODE, "a plugin waits for a busy service", "constexpr auto Patience = std::chrono::milliseconds(400);", "constexpr auto Patience = std::chrono::milliseconds(5000);"),
 (N, NODE, "decisions not told", "            c.teller->tell(e);\n", ""),
 (A, NODE, "two services on one address", "other.connect(AudioPort::kTipcType, AudioPort::kTipcInstance, 100, 50)", "false"),
 (A, NODE, "a frozen plugin waited for", "    ::setsockopt(ref.client().fd(), SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof limit);\n", ""),
 (N, NODE, "a seat said that nobody knows", "if (seatFile_.empty()) return {};", ""),
 (N, NODE, "a turn that cannot be has a seat", "if (!begins || begins > ends || ends > now) return {Heard::NotDetermined, true};", ""),
 (N, NODE, "a turn without times has a seat", "if (!begins || ", "if ("),
 (N, NODE, "a turn that has not ended has a seat", " || ends > now)", ")"),
 (N, NODE, "nothing said is nobody", "errno == ENOENT ? Heard::Driver : Heard::NotDetermined", "Heard::NotDetermined"),
 (N, NODE, "any other word is the driver", ': word == "rear" ? Heard::Rear\n                                                                                             : Heard::NotDetermined', ': word == "rear" ? Heard::Rear\n                                                                                             : Heard::Driver'),
 (A, NODE, "the front passenger taken for the driver", "HeardSeat_HEARD_FRONT_PASSENGER", "HeardSeat_HEARD_DRIVER"),
 (A, NODE, "the stand-in not said", "    out.stand_in = heard.standIn;\n", ""),
 # where a call is heard
 (A, NODE, "the car's route taken for the handset", "ROUTE_CAR) ask.car = true;", "ROUTE_CAR) ask.car = false;"),
 (A, NODE, "a route that is none taken for the handset", "ROUTE_HANDSET) ask.car = false;", "ROUTE_HANDSET || !ask.car) ask.car = false;"),
 (A, NODE, "a route's role not read", "    ask.role = m.role;\n    if (m.route", "    if (m.route"),
 (N, NODE, "a route asked of a part of another role", ' || stream->second.role != "call")', ")"),
 (N, NODE, "a route asked without a granted turn", "    if (!service_.policy().granted(stream->second.stream)) return refused(Reason::Denied);\n", ""),
 (N, NODE, "no card said done", "case CallCard::Outcome::NoCard: return refused(Reason::NoDevice);", "case CallCard::Outcome::NoCard: return refused(Reason::None);"),
 (N, NODE, "a card without the profile said done", "case CallCard::Outcome::Failed: break;", "case CallCard::Outcome::Failed: return refused(Reason::None);"),
 # a call's mute, the car's own side
 (N, NODE, "a mute asked of a part of another role", ' || stream->second.role != "call") return refused(Reason::UnknownStream);\n    if (!service_.policy().granted(stream->second.stream)) return refused(Reason::Denied);\n    if (!mute_', ') return refused(Reason::UnknownStream);\n    if (!service_.policy().granted(stream->second.stream)) return refused(Reason::Denied);\n    if (!mute_'),
 (N, NODE, "a mute asked without a granted turn", "    if (!service_.policy().granted(stream->second.stream)) return refused(Reason::Denied);\n    if (!mute_", "    if (!mute_"),
 (A, NODE, "a mute's on not read", "    ask.on = m.on;\n", ""),
 (N, NODE, "the answer does not say muted", "a.muted = (muting_ && muting_->plugin == ask.plugin) ||", "a.muted = false ||"),
 (N, NODE, "another plugin told its call is muted", "a.muted = (muting_ && muting_->plugin == ask.plugin) ||", "a.muted = bool(muting_) ||"),
 (N, NODE, "the mute outlives a turn given back or run out", "            c.teller->tell(e);\n        }\n    settle();", "            c.teller->tell(e);\n        }"),
 (N, NODE, "the mute outlives its plugin's process", "            c.teller->tell(e);\n        }\n    settle();", "            c.teller->tell(e);\n        }\n    if (e.reason != Reason::OwnerGone) settle();"),
 (N, NODE, "a granted Call turn not heard", 'if (s.role == "call" && service_.policy().granted(s.stream)) return true;', "if (false) return true;"),
 (N, NODE, "heard without a Call turn", "const bool on = !callGranted() || muting_ || kept_;", "const bool on = muting_ || kept_;"),
 (N, NODE, "the holder's mute not applied", "const bool on = !callGranted() || muting_ || kept_;", "const bool on = !callGranted() || kept_;"),
 (N, NODE, "the state not applied at the start", "    apply();  // at once: no Call turn yet", "    // at once: no Call turn yet"),
 (N, NODE, "the turns' changes not applied", "    apply();  // a Call turn granted, or none left\n", ""),
 (N, NODE, "the holder's mute outlives its turn", "        over = muting_->plugin;\n        muting_.reset();\n", "        over = muting_->plugin;\n"),
 # a call's mute over the service's restart: fail closed
 (N, NODE, "a kept mute heard with a turn", "const bool on = !callGranted() || muting_ || kept_;", "const bool on = !callGranted() || muting_;"),
 (N, NODE, "a kept mute's end not applied", "    apply();  // heard if a Call turn is granted", "    // heard if a Call turn is granted"),
 (N, NODE, "a marker made up at the start", "if (!marker_.empty() && (::access(marker_.c_str(), F_OK) == 0 || errno != ENOENT))", "if (!marker_.empty())"),
 (N, NODE, "the marker left after an off", "    if (!ask.on) mark(false);\n", ""),
 (N, NODE, "the marker left after the turn", "    if (!over) return;\n    mark(false);\n", "    if (!over) return;\n"),
 (N, NODE, "the marker left when a kept mute ends", "    apply();  // heard if a Call turn is granted; else muted still, as born\n    mark(false);\n", "    apply();  // heard if a Call turn is granted; else muted still, as born\n"),
 (N, NODE, "no marker written", "    if (ask.on) mark(true);  // before any answer says muted\n", ""),
 (N, NODE, "the marker ignored at the start", "if (!marker_.empty() && (::access", "if (false && (::access"),
 (N, NODE, "the holder not told of a kept mute", " || (kept_ && kept_->holder && kept_->holder->plugin == ask.plugin);", ";"),
 (N, NODE, "the holder's turn not taken for it", "    if (kept_ && !kept_->holder)  // the Call holder", "    if (false)  // the Call holder"),
 (N, NODE, "a kept mute outlives the holder's word", "    kept_.reset();  // a mute kept over a restart: the Call holder has said\n", ""),
 (N, NODE, "a kept mute outlives the holder's turn", "    if (kept_ && kept_->holder && !policy.held(kept_->holder->stream)) unkeep(\"the Call part's turn is over\");\n", ""),
 (N, NODE, "a kept mute without a turn never ends", "if (!kept_->holder && std::chrono::steady_clock::now() >= kept_->until)", "if (false)"),
 (N, NODE, "a kept mute ends before 10 s", "KeptWait = std::chrono::seconds(10);", "KeptWait = std::chrono::seconds(2);"),
 (N, NODE, "a kept mute outlives the call's microphones", "    if (mute_ && mute_->present() == CallMute::Presence::None) unkeep(", "    if (false) unkeep("),
 (N, NODE, "a graph not known yet taken for none", "mute_->present() == CallMute::Presence::None", "mute_->present() != CallMute::Presence::Some"),
 ("audio/Policy.cpp", NODE, "a turn that ran out still holds the mute", "(l.state == LeaseState::Active || l.state == LeaseState::Suspended)", "l.state != LeaseState::Released"),
 ("audio/Policy.cpp", NODE, "a turn that waits taken for granted", "if (l.stream == stream && l.state == LeaseState::Active) return true;", "if (l.stream == stream) return true;"),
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
