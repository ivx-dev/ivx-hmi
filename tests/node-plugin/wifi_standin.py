#!/usr/bin/env python3
"""connman 2.0 as far as plugins/wifi speaks to it, on a bus of the test's own: Manager, the technology wifi, services, and the agent that it
asks for a passphrase. The networks are invented. org.ivx.test.Connman.Do takes a word and changes something or says what happened; what
happened is kept as words, never a passphrase.

    wifi_standin.py ADDRESS
"""
import sys

from gi.repository import Gio, GLib

XML = """<node>
<interface name="net.connman.Manager">
  <method name="GetProperties"><arg type="a{sv}" direction="out"/></method>
  <method name="GetTechnologies"><arg type="a(oa{sv})" direction="out"/></method>
  <method name="GetServices"><arg type="a(oa{sv})" direction="out"/></method>
  <method name="RegisterAgent"><arg type="o" direction="in"/></method>
  <signal name="ServicesChanged"><arg type="a(oa{sv})"/><arg type="ao"/></signal>
</interface>
<interface name="net.connman.Technology">
  <method name="SetProperty"><arg type="s" direction="in"/><arg type="v" direction="in"/></method>
  <method name="Scan"/>
</interface>
<interface name="net.connman.Service">
  <method name="Connect"/><method name="Disconnect"/><method name="Remove"/>
</interface>
<interface name="org.ivx.test.Connman"><method name="Do"><arg type="s" direction="in"/><arg type="s" direction="out"/></method></interface>
</node>"""
INFO = {i.name: i for i in Gio.DBusNodeInfo.new_for_xml(XML).interfaces}
MANAGER, TECH, TEST = "/", "/net/connman/technology/wifi", "/org/ivx/test/Connman"
PASSWORD = "Office-Pa55word"    # of every network of these that has one


def network(name, security, strength, **more):
    return dict(name=name, security=[security], strength=strength, state="idle", error="", favorite=False, immutable=False, address="", behaviour="", **more)


NETWORKS = {
    "office": network("Office", "psk", 82),
    "corner": network("Corner Cafe", "none", 64),
    "library": network("Library Staff", "ieee8021x", 58),
    "old": network("Old Printer", "wep", 35),
    "workshop": network("Workshop", "psk", 47),
    "attic": network("Attic", "psk", 22),
    "lift": network("Lift Shaft", "psk", 12),
    "hidden": network("", "psk", 55, hidden_name="Back Office"),
}
NETWORKS["workshop"].update(favorite=True, immutable=True)
NETWORKS["attic"]["behaviour"] = "no_address"
NETWORKS["lift"]["behaviour"] = "weak"


class Connman:
    def __init__(self, bus):
        self.bus, self.powered, self.agent, self.pending, self.ids, self.events = bus, True, None, {}, [], []
        self.networks = {key: dict(value) for key, value in NETWORKS.items()}

    def path(self, key):
        return "/net/connman/service/wifi_" + key

    # ---- the objects
    def export(self, path, interface):
        self.ids.append(self.bus.register_object(path, INFO[interface], self.call, None, None))

    def appear(self):
        self.export(MANAGER, "net.connman.Manager")
        self.export(TECH, "net.connman.Technology")
        for key in self.networks:
            self.export(self.path(key), "net.connman.Service")
        self.bus.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "RequestName",
                           GLib.Variant("(su)", ("net.connman", 0)), None, 0, -1, None)

    def go(self):
        self.bus.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "ReleaseName",
                           GLib.Variant("(s)", ("net.connman",)), None, 0, -1, None)
        for one in self.ids:
            self.bus.unregister_object(one)
        self.ids, self.agent, self.pending = [], None, {}

    def changed(self):
        if self.ids:
            self.bus.emit_signal(None, MANAGER, "net.connman.Manager", "ServicesChanged", GLib.Variant("(a(oa{sv})ao)", ([], [])))

    def services(self):
        out = []
        for key, n in self.networks.items():
            if not self.powered:
                break
            p = {"Type": GLib.Variant("s", "wifi"), "Security": GLib.Variant("as", n["security"]), "State": GLib.Variant("s", n["state"]),
                 "Strength": GLib.Variant("y", n["strength"]), "Favorite": GLib.Variant("b", n["favorite"]),
                 "Immutable": GLib.Variant("b", n["immutable"]), "AutoConnect": GLib.Variant("b", n["favorite"]),
                 "IPv4": GLib.Variant("a{sv}", {"Address": GLib.Variant("s", n["address"])} if n["address"] else {})}
            if n["name"]:
                p["Name"] = GLib.Variant("s", n["name"])
            if n["error"]:
                p["Error"] = GLib.Variant("s", n["error"])
            out.append((self.path(key), p))
        return out

    # ---- what is called
    def call(self, bus, sender, path, interface, method, parameters, invocation):
        args = parameters.unpack()
        if method == "GetProperties":
            invocation.return_value(GLib.Variant("(a{sv})", ({},)))
        elif method == "GetTechnologies":
            invocation.return_value(GLib.Variant("(a(oa{sv}))", ([(TECH, {"Powered": GLib.Variant("b", self.powered), "Type": GLib.Variant("s", "wifi")})],)))
        elif method == "GetServices":
            invocation.return_value(GLib.Variant("(a(oa{sv}))", (self.services(),)))
        elif method == "RegisterAgent":
            self.agent = (sender, args[0])
            self.events.append("agent")
            invocation.return_value(None)
        elif method == "SetProperty":
            self.powered = args[1]
            self.events.append("power on" if self.powered else "power off")
            for n in self.networks.values():
                n.update(state="idle", address="")
            invocation.return_value(None)
            self.changed()
        elif method == "Scan":
            def scanned():
                if "new" not in self.networks:
                    self.networks["new"] = network("Newcomer", "none", 91)
                    self.export(self.path("new"), "net.connman.Service")
                self.changed()
                invocation.return_value(None)
                return False
            self.events.append("scan")
            GLib.timeout_add(700, scanned)
        elif method == "Do":
            self.do(args[0], invocation)
        else:
            self.service(path.rsplit("wifi_", 1)[1], method, invocation)

    def service(self, key, method, invocation):
        n = self.networks[key]
        self.events.append(f"{method.lower()} {key}")
        if method == "Connect":
            self.connect(key, invocation)
        elif method == "Disconnect":
            waiting = self.pending.pop(key, None)
            if waiting:
                waiting.return_dbus_error("net.connman.Error.OperationAborted", "stopped")
            n.update(state="idle", address="")
            invocation.return_value(None)
            self.changed()
        elif method == "Remove":
            if not (n["favorite"] or n["state"] == "failure" or n["error"]):
                return invocation.return_dbus_error("net.connman.Error.NotSupported", "not kept")
            n.update(favorite=False, error="", state="idle", address="")
            invocation.return_value(None)
            self.changed()

    def failed(self, key, error, invocation):
        self.networks[key].update(error=error, state="failure")
        self.changed()
        invocation.return_dbus_error("net.connman.Error.Failed", "failed")

    def connect(self, key, invocation):
        n = self.networks[key]
        if n["state"] in ("ready", "online"):
            return invocation.return_dbus_error("net.connman.Error.AlreadyConnected", "connected")
        n.update(state="association", error="" if n["error"] != "invalid-key" else n["error"])
        self.pending[key] = invocation
        self.changed()
        hidden = "hidden_name" in n and not n["name"]
        if "psk" in n["security"] and (not n["favorite"] or n["error"] == "invalid-key") or hidden:
            fields = {}
            if hidden:
                fields["Name"] = GLib.Variant("a{sv}", {"Type": GLib.Variant("s", "string"), "Requirement": GLib.Variant("s", "mandatory")})
            if "psk" in n["security"]:
                fields["Passphrase"] = GLib.Variant("a{sv}", {"Type": GLib.Variant("s", "psk"), "Requirement": GLib.Variant("s", "mandatory")})
            self.ask(self.path(key), fields, lambda said: self.answered(key, said))
        else:
            self.associate(key)

    def ask(self, path, fields, then):
        def done(bus, result):
            try:
                then(bus.call_finish(result).unpack()[0])
            except GLib.Error as error:
                then(Gio.DBusError.get_remote_error(error) or "no answer")
        self.bus.call(self.agent[0], self.agent[1], "net.connman.Agent", "RequestInput", GLib.Variant("(oa{sv})", (path, fields)),
                      GLib.VariantType("(a{sv})"), 0, 5000, None, done)

    def answered(self, key, said):
        n, invocation = self.networks[key], self.pending.get(key)
        if not invocation:
            return
        if isinstance(said, str):
            self.events.append(f"agent said no to {key}")
            self.pending.pop(key)
            n.update(state="idle")
            self.changed()
            return invocation.return_dbus_error("net.connman.Error.OperationAborted", "no input")
        if "hidden_name" in n and not n["name"] and said.get("Name") != n["hidden_name"]:
            self.events.append("no such hidden one")
            return self.failed(key, "connect-failed", self.pending.pop(key))
        right = "psk" not in n["security"] or said.get("Passphrase") == PASSWORD
        self.events.append(f"password {'right' if right else 'wrong'} for {key}")
        if not right:
            def reported(bus, result):
                bus.call_finish(result)
                self.failed(key, "invalid-key", self.pending.pop(key))
            return self.bus.call(self.agent[0], self.agent[1], "net.connman.Agent", "ReportError",
                                 GLib.Variant("(os)", (self.path(key), "invalid-key")), None, 0, 5000, None, reported)
        self.associate(key)

    def associate(self, key):
        n = self.networks[key]

        def done():
            invocation = self.pending.pop(key, None)
            if not invocation:
                return False
            if n["behaviour"] == "weak":
                self.failed(key, "connect-failed", invocation)
                return False
            for other in self.networks.values():
                if other is not n:
                    other.update(state="idle", address="")
            n.update(state="ready", error="", favorite=True, address="169.254.7.7" if n["behaviour"] == "no_address" else "192.0.2.10")
            if "hidden_name" in n:
                n["name"] = n["hidden_name"]
            if n["behaviour"] not in ("no_address", "no_internet") and "psk" in n["security"]:
                n["state"] = "online"
            invocation.return_value(None)
            self.changed()
            return False
        GLib.timeout_add(2500 if n["behaviour"] == "slow" else 150, done)

    # ---- the test's words
    def do(self, word, invocation):
        say = lambda text="ok": invocation.return_value(GLib.Variant("(s)", (text,)))
        what, _, which = word.partition(" ")
        if what == "events":
            say("|".join(self.events))
            self.events = []
        elif what == "gone":
            self.go()
            say()
        elif what == "back":
            self.appear()
            say()
        elif what == "slow":
            self.networks[which]["behaviour"] = "slow"
            say()
        elif what == "state":
            say(self.networks[which]["state"])
        elif what == "agent":
            say(f"{self.agent[0]} {self.agent[1]}" if self.agent else "none")
        elif what == "ask":     # a passphrase for a network, whether anybody wants to join it or not
            fields = {"Passphrase": GLib.Variant("a{sv}", {"Requirement": GLib.Variant("s", "mandatory")})}
            self.ask(self.path(which), fields, lambda said: say(said if isinstance(said, str) else "answered"))
        else:
            say("what?")


bus = Gio.DBusConnection.new_for_address_sync(
    sys.argv[1], Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)
connman = Connman(bus)
bus.register_object(TEST, INFO["org.ivx.test.Connman"], connman.call, None, None)
connman.appear()
bus.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "RequestName",
              GLib.Variant("(su)", ("org.ivx.test.Connman", 0)), None, 0, -1, None)
print("ready", flush=True)
GLib.MainLoop().run()
