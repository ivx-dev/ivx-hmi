import QtQml

// What the card and the panel share: the air in words, as Nina Live's Sensors card says it (nina-sensors-card.js).
QtObject {
    id: air
    required property QtObject model

    readonly property var zones: model.state.zones ?? []
    // Folded: what is measured, a dash if nothing is, and the fan. What is only set is not the air: it is in the panel.
    readonly property string line: {
        if (!zones.length) return qsTr("no sensor yet")
        const known = zones.map(z => [z.celsius === undefined ? "" : degrees(z.celsius), fan(z)].filter(s => s).join(" "))
        const parts = zones.map((z, i) => known[i] && z.name + " " + known[i]).filter(s => s)
        if (!zones.some(z => z.celsius !== undefined)) parts.unshift(qsTr("cabin –"))
        return (model.state.standIn ? qsTr("Stand-in: ") : "") + parts.join(" · ")
    }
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
