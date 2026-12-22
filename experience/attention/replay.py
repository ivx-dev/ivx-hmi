"""M0 deterministic host simulator. Uses the pinned IVX-API host oracle in-process."""
import ctypes as c
from itertools import count
import json
import os
from pathlib import Path
import sys

# The pinned oracle consumes its descriptor directory as sys.argv[1].
sys.path.insert(0, sys.argv.pop(1))
import test_protocol as api

pb = api.pb
root = Path(sys.argv[1])
# The shared reducer built from policy.cpp next to this file; the caller builds it.
policy = c.CDLL(os.environ["IVX_POLICY_LIB"])


class Claim(c.Structure):
    _fields_ = [(name, c.c_uint64) for name in
                ("source", "id", "activity", "rank", "expires", "eligible")]


policy.ivx_select.argtypes = [c.POINTER(Claim), c.c_size_t, c.c_uint64, c.c_uint64]
policy.ivx_select.restype = c.c_int


class Cabin:
    """One trace, one injected clock and fresh domain doubles."""

    def __init__(self, fixture):
        self.now = api.NOW
        self.dial = api.Dial(count(fixture["first_request"]))
        self.dial.propose(api.decision())
        self.dial.apply(api.receipt())
        self.radio = api.Service(dial=self.dial)
        self.nina = True
        self.foreground = "radio"
        self.audio = {"active": None, "pending": None, "generation": 1}
        self.manual_pause = self.interrupted = False
        self.temperature = None
        self.queued = None
        self.permission = True

    def choose(self, requested):
        # The host provides an already reconciled cut. Attention is distinct
        # from a held physical gesture and from domain grants.
        options = [("radio", 4, True), ("map", 1, requested == "map"),
                   ("nina", 3, self.nina and requested == "nina"),
                   ("phone", 0, requested == "phone")]
        claims = (Claim * len(options))(*[
            Claim(i, 1, i, rank, api.END, int(allowed))
            for i, (_, rank, allowed) in enumerate(options, 1)])
        incumbent = [name for name, _, _ in options].index(self.foreground) + 1
        index = policy.ivx_select(claims, len(claims), incumbent, self.now)
        if index < 0:
            raise ValueError("No valid foreground")
        self.foreground = options[index][0]
        return self.foreground

    def step(self, event, *args):
        d, radio = self.dial, self.radio
        if event == "turn" or event == "queue":
            op = d.route(api.turn(args[0], received_ns=self.now), self.now)
            if op is None:
                return "blocked"
            if isinstance(op, pb.ZoomStep):
                return ["zoom", op.sequence, op.binding_revision]
            if event == "queue":
                self.queued = op
                return ["queued", op.request_id]
            if radio.submit(op, self.now, self.permission) != pb.OK:
                raise ValueError("unexpected radio denial")
            return ["tune", op.sequence, op.binding_revision, op.expected_state_revision]
        if event == "confirm":
            op = radio.active
            radio.result(pb.CONFIRMED, op, now=self.now, evidence_id=args[0], hz=args[1])
            state = radio.mirror.current
            if (api.lookup(radio, op).phase != pb.CONFIRMED
                    or not d.radio.install(state, self.now)):
                raise ValueError("missing current effect")
            return [state.state_revision, state.frequency_hz]
        if event == "ack":
            op = radio.active
            radio.result(pb.ACKNOWLEDGED, op, now=self.now)
            return [api.lookup(radio, op).phase == pb.CONFIRMED, radio.mirror.current.state_revision]
        if event == "expire":
            op = radio.active
            radio.expire(self.now)
            return [api.lookup(radio, op).phase == pb.UNCONFIRMED, radio.mirror.current is None]
        if event == "release":
            d.release()
            return "released"
        if event == "offer":
            owner = self.choose(args[0])
            mode = pb.FM_STEP if owner == "radio" else pb.MAP_ZOOM
            d.propose(api.decision(args[1], mode, nina_session=d.nina if owner == "nina" else 0))
            return owner
        if event == "apply":
            d.apply(api.receipt(*args), now=self.now)
            return d.active.binding_revision if d.active else None
        if event == "lose_nina":
            self.nina = False
            d.lose_nina()
            return [self.choose("nina"), d.active is None]
        if event == "end_call":
            return [self.choose("radio"), self.audio["active"]]
        if event == "capture":
            # Inject a fresh, authorized pre-ring state from the audio double.
            if self.foreground == "phone":
                raise ValueError("assistant activation denied during a call")
            active, pending = args
            self.audio.update(active=active, pending=pending)
            return [active, pending, self.audio["generation"]]
        if event == "ring":
            self.audio.update(active=None, pending=None, generation=self.audio["generation"] + 1)
            return [self.choose("phone"), self.audio["active"], self.audio["pending"]]
        if event == "late_grant":
            if args[1] == self.audio["generation"] and self.foreground != "phone":
                self.audio["active"] = args[0]
            return self.audio["active"]
        if event in ("pause", "interrupt", "resume_eligible"):
            if event == "pause":
                self.manual_pause = True
            else:
                self.interrupted = event == "interrupt"
            return "playing" if not (self.manual_pause or self.interrupted) else "paused"
        if event == "observe":
            self.temperature = (args[0], self.now + args[1])
        if event in ("observe", "read"):
            return self.temperature[0] if self.temperature and self.now < self.temperature[1] else None
        if event == "advance":
            if args[0] < 0:
                raise ValueError("clock regression")
            self.now += args[0]
            return self.now
        if event == "switch_profile":
            self.permission = False
            d.invalidate(profile_session=api.SCOPE["profile_session"] + 1)
            return [self.permission, d.active is None]
        if event == "restart":
            d.invalidate(service_epoch=api.SCOPE["service_epoch"] + 1)
            self.radio = api.Service(dial=d)
            return [self.radio.active is None, self.radio.calls]
        if event == "deliver_queued":
            reason = radio.submit(self.queued, self.now, self.permission)
            return [reason == pb.FORBIDDEN, reason == pb.STALE, radio.calls]
        raise ValueError(f"Unknown event {event}")


def replay(events):
    cabin = Cabin(json.loads((root / "fixtures/host.json").read_text()))
    return [cabin.step(*event) for event in events]


def main():
    scenarios = json.loads((root / "scenarios/m0.json").read_text())
    expected = json.loads((root / "expected/m0.json").read_text())
    if (set(scenarios) != set(expected) or len(scenarios) != 8
            or any(not events for events in scenarios.values())):
        raise ValueError("scenario inventory mismatch")
    for name, events in scenarios.items():
        trace = replay(events)
        if json.dumps(trace) != json.dumps(expected[name]) or trace != replay(events):
            raise ValueError(f"{name}: got {trace}, expected {expected[name]}")
        print(json.dumps({"scenario": name, "trace": trace, "tier": "V1", "result": "PASS"}))


if __name__ == "__main__":
    main()
