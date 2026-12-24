import IVX.Catalog

// For the tests: a line a zone, and the knob of each.
Content {
    id: panel
    readonly property var zones: model.state.zones ?? []
    line: qsTr("a stand-in, for tests")

    List {
        objectName: "test-air.zones"
        tiles: true
        items: panel.zones.map(z => ({key: z.name, name: z.name, words: z.on ? `${z.set}° ${z.setPhase} · ${z.fan} % ${z.fanPhase}` : "off"}))
        onChosen: key => panel.model.call("hand", {zone: key, celsius: panel.zones.find(z => z.name === key).set + 1})
    }
}
