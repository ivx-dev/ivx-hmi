import QtQml

// What the card and the panel share: the air in words, as Nina Live's Sensors card says it (nina-sensors-card.js).
QtObject {
    id: air
    required property QtObject model

    readonly property var zones: model.state.zones ?? []
    // Folded: what the two front seats are set to, the driver's first, and nothing else (the owner, 24 December 2026).
    readonly property string line: !zones.length ? qsTr("no sensor yet")
        : ["driver", "passenger"].map(name => degrees(zones.find(z => z.name === name)?.set)).join("   |   ")
    // Opened, a tile a zone. A number that is only set says so.
    readonly property var tiles: zones.map(z => {
        const measured = z.celsius !== undefined || z.set === undefined
        return {key: z.name, time: z.name, name: measured ? degrees(z.celsius) : set(z),
                words: [measured ? set(z) : "", fan(z)].filter(s => s).join(" · ")}
    })

    function degrees(value) { return value === undefined ? "–" : Number(value).toFixed(1) + "°" }
    function fan(zone) { return zone.fan === undefined ? "" : zone.fan ? qsTr("fan %1 %").arg(zone.fan) : qsTr("fan off") }
    function set(zone) { return zone.set === undefined ? "" : qsTr("set %1").arg(degrees(zone.set)) }
}
