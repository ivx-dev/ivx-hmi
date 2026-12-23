import IVX.Catalog

// The full presentation. Only the catalog's elements (ivi-core/catalog/README.md): the look, the head and the
// ground are the same for every plugin and not this file's.
Content {
    id: panel
    line: qsTr("Counting")

    Heading {
        objectName: "@PACKAGE@.title"
        text: String(panel.model.state.count ?? "")
    }
    Button {
        objectName: "@PACKAGE@.play"
        text: qsTr("Add one")
        enabled: panel.model.available
        onPressed: panel.model.call("add", {more: 1})
    }
}
