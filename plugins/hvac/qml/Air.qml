import QtQml

// What the card and the panel share: the air in words, as Nina Live's Sensors card says it (nina-sensors-card.js).
QtObject {
    id: air
    required property QtObject model

    readonly property var zones: model.state.zones ?? []
    // Folded: the zones, each with what is known of it.
    readonly property string line: !zones.length ? qsTr("no sensor yet")
        : (model.state.standIn ? qsTr("Stand-in: ") : "") + zones.map(z => [z.name, degrees(z.celsius), fan(z)].filter(s => s).join(" ")).join(" · ")

    function degrees(value) { return value === undefined ? "–" : Number(value).toFixed(1) + "°" }
    function fan(zone) { return zone.fan === undefined ? "" : zone.fan ? qsTr("fan %1 %").arg(zone.fan) : qsTr("fan off") }
    function set(zone) { return zone.set === undefined ? "" : qsTr("set %1").arg(degrees(zone.set)) }
}
