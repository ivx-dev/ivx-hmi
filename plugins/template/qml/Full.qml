import IVX.Catalog

// The expanded view from two thirds of the screen on; wider it is the same one. Only the catalog's elements
// (ivi-core/catalog/README.md): the look, the head and the ground are the same for every plugin and not this file's.
Content {
    id: full
    line: qsTr("Counting")

    Heading {
        objectName: "@PACKAGE@.title"
        text: String(full.model.state.count ?? "")
    }
    Button {
        objectName: "@PACKAGE@.play"
        text: qsTr("Add one")
        enabled: full.model.available
        onPressed: full.model.call("add", {more: 1})
    }
}
