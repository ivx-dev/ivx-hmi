import IVX.Catalog

// The expanded view in a third of the screen: the one thing that a person does here, large. What is chosen or open is in
// the state and not in this file: Full.qml takes its place when there is more room (ivi-core/README.md, two faces).
Content {
    id: simple
    line: qsTr("Counting")

    Button {
        objectName: "@PACKAGE@.play"
        text: qsTr("Add one to %1").arg(simple.model.state.count ?? 0)
        enabled: simple.model.available
        onPressed: simple.model.call("add", {more: 1})
    }
}
