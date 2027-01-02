import IVX.Catalog
import QtQml

// The Wi-Fi: the networks, strongest first, and beside them what is open of one; a password is typed in its own face, with its field at the top,
// for the keys take the lower half. What is to be pressed is 48 high at least.
//
// A password is in the field and in `typed` from the typing until Connect, which clears both, as does leaving the face. The keys come, and the
// field takes input, only while the car is parked (model.typing); a known network and an open one are joined at any time.
Content {
    id: full
    readonly property var wifi: full.model.state
    readonly property bool typing: full.model.typing ?? false
    readonly property bool usable: full.model.available && wifi.status === "on"
    readonly property var networks: wifi.networks ?? []
    readonly property bool joining: (wifi.connecting ?? "") !== ""
    property string face: ""          // "", "password" (of `chosen`), "other"
    property string chosen: ""        // a network of the list
    readonly property var picked: networks.find(n => n.network === chosen) ?? null
    property string named             // what was typed: the other network's name
    property string typed             // and the password
    property bool shown: false

    line: wifi.headline ?? ""

    function leave() {
        full.forceActiveFocus()          // what is being typed is ended first
        face = ""
        named = ""
        typed = ""
        shown = false
        otherName.value = " "; otherName.value = ""
        password.value = " "; password.value = ""
    }
    function choose(network) {
        const n = networks.find(one => one.network === network)
        if (!n) return
        chosen = network
        if (joining || n.link !== "" || n.known) return
        if (n.security === "open") full.model.call("connect", {network: network})
        else if (n.security === "password") face = "password"
    }
    function send() {
        full.forceActiveFocus()          // the field's text is ours only when its typing ends
        if (face === "other") full.model.call("join", {name: named, password: typed})
        else full.model.call("connect", {network: chosen, password: typed})
        leave()
    }
    function why(problem) {
        return {wrong_password: qsTr("Wrong password"), out_of_reach: qsTr("Too weak or out of reach"), no_address: qsTr("It gave no address"),
                not_found: qsTr("No such network here"), not_usable: qsTr("This kind of network cannot be used here"),
                needs_password: qsTr("It asks for the password again"), unavailable: qsTr("Wi-Fi does not answer")}[problem] ?? qsTr("It did not connect")
    }
    function strength(bars) { return [qsTr("Weak"), qsTr("Fair"), qsTr("Good"), qsTr("Strong")][bars - 1] ?? "" }
    function row(n) {
        const words = [strength(n.bars), n.security === "open" ? qsTr("no password") : n.security === "password" ? qsTr("password") : qsTr("cannot be used here")]
        if (n.fixed) words.push(qsTr("set up with the car"))
        else if (n.known) words.push(qsTr("known"))
        return {key: n.network, name: n.name, words: words.join(" · "), on: n.network === chosen,
                signs: (n.security === "open" ? [] : ["lock"]).concat("wifi" + n.bars),
                mark: n.link === "online" ? qsTr("Connected") : n.link === "connected" ? qsTr("No internet") : n.link === "joining" ? qsTr("Connecting") : ""}
    }

    onTypingChanged: if (!typing) { typed = ""; named = "" }
    property Connections watch: Connections {
        target: full.model
        function onStateChanged() {
            if (full.face === "password" && !full.picked) full.leave()     // it is gone from the list
        }
    }

    // ---- a password, or a network that hides its name
    Heading {
        objectName: "wifi.ask"
        visible: full.face !== ""
        text: full.face === "other" ? qsTr("Other network") : qsTr("Password for %1").arg(full.picked ? full.picked.name : "")
    }
    Row {
        visible: full.face !== ""
        Field {
            id: otherName
            objectName: "wifi.name"
            visible: full.face === "other"
            width: 220
            height: 48
            allowed: full.typing
            hint: full.typing ? qsTr("Name") : qsTr("While parked")
            onChanged: value => full.named = value
        }
        Field {
            id: password
            objectName: "wifi.password"
            width: full.face === "other" ? 220 : 320
            height: 48
            kind: full.shown ? "shown" : "secret"
            allowed: full.typing
            hint: full.typing ? qsTr("Password") : qsTr("While parked")
            onChanged: value => full.typed = value
        }
        Button { objectName: "wifi.show"; height: 48; ghost: true; icon: full.shown ? "eye_off" : "eye"; text: full.shown ? qsTr("Hide") : qsTr("Show"); onPressed: full.shown = !full.shown }
        Button { objectName: "wifi.join"; height: 48; text: qsTr("Connect"); enabled: full.usable && full.typing && !full.joining; onPressed: full.send() }
        Button { objectName: "wifi.cancel"; height: 48; ghost: true; text: qsTr("Cancel"); onPressed: full.leave() }
    }
    Note {
        objectName: "wifi.parked"
        visible: full.face !== "" && !full.typing
        text: qsTr("A password is typed while the car is parked.")
    }

    // ---- the switch and what is asked of all of it
    Row {
        visible: full.face === ""
        Switch {
            objectName: "wifi.power"
            height: 48
            enabled: full.model.available && (full.wifi.status === "on" || full.wifi.status === "off")
            on: full.wifi.status === "on"
            onToggled: on => full.model.call("power", {on: on})
        }
        Button {
            objectName: "wifi.scan"
            height: 48
            ghost: true
            text: full.wifi.scanning ? qsTr("Searching…") : qsTr("Search again")
            busy: full.wifi.scanning ?? false
            enabled: full.usable && !full.wifi.scanning
            onPressed: full.model.call("scan")
        }
        Button { objectName: "wifi.other"; height: 48; ghost: true; text: qsTr("Other network"); enabled: full.usable && !full.joining; onPressed: { full.chosen = ""; full.face = "other" } }
    }

    // ---- what goes on, or what failed
    Row {
        visible: full.face === "" && full.joining
        Heading { objectName: "wifi.connecting"; width: Math.min(implicitWidth, 600); text: qsTr("Connecting to %1…").arg(full.wifi.connecting_name ?? "") }
        Button { objectName: "wifi.stop"; height: 48; ghost: true; text: qsTr("Stop"); onPressed: full.model.call("disconnect", {network: full.wifi.connecting}) }
    }
    Row {
        visible: full.face === "" && !full.joining && (full.wifi.problem ?? "") !== ""
        Trouble {
            objectName: "wifi.problem"
            width: Math.min(560, full.width - 200)
            text: (full.wifi.problem_name ? full.wifi.problem_name + ": " : "") + full.why(full.wifi.problem)
        }
        Button {
            objectName: "wifi.again"
            height: 48
            text: qsTr("Type it again")
            visible: (full.wifi.problem === "wrong_password" || full.wifi.problem === "needs_password")
                     && full.networks.some(n => n.network === full.wifi.problem_network && !n.fixed)
            onPressed: { full.chosen = full.wifi.problem_network; full.face = "password" }
        }
    }

    Empty {
        objectName: "wifi.none"
        visible: full.face === "" && (full.wifi.status !== "on" || full.networks.length === 0)
        text: !full.model.available ? qsTr("Starting…") : full.wifi.status === "on" ? qsTr("No network found") : full.wifi.headline ?? ""
    }

    Beside {
        visible: full.face === "" && full.wifi.status === "on" && full.networks.length > 0
        share: 0.6
        first: [
            List {
                objectName: "wifi.networks"
                items: full.networks.map(full.row)
                onChosen: key => full.choose(key)
            }
        ]
        Heading { objectName: "wifi.picked"; visible: full.picked !== null; text: full.picked ? full.picked.name : "" }
        Note { visible: full.picked === null; text: qsTr("Press a network to join it.") }
        Note {
            objectName: "wifi.unusable"
            visible: full.picked !== null && (full.picked.security === "wep" || full.picked.security === "enterprise")
            text: full.why("not_usable")
        }
        Note { objectName: "wifi.fixed"; visible: full.picked !== null && full.picked.fixed; text: qsTr("Set up with the car") }
        Controls {
            visible: full.picked !== null && (full.picked.security === "open" || full.picked.security === "password")
            Button {
                objectName: "wifi.connect"
                height: 48
                text: qsTr("Connect")
                visible: full.picked !== null && full.picked.link === ""
                enabled: full.usable && !full.joining
                onPressed: {
                    if (!full.picked.known && full.picked.security === "password") full.face = "password"
                    else full.model.call("connect", {network: full.chosen})
                }
            }
            Button {
                objectName: "wifi.disconnect"
                height: 48
                ghost: true
                text: qsTr("Disconnect")
                visible: full.picked !== null && full.picked.link !== ""
                enabled: full.usable
                onPressed: full.model.call("disconnect", {network: full.chosen})
            }
            Button {
                objectName: "wifi.forget"
                height: 48
                ghost: true
                text: qsTr("Forget")
                visible: full.picked !== null && full.picked.known && !full.picked.fixed
                enabled: full.usable
                onPressed: full.model.call("forget", {network: full.chosen})
            }
        }
    }
}
