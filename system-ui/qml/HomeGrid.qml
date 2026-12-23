import QtQuick
import QtQuick.Layouts

// Home (IVX-HMI 20.4): cells of one size in two rows, three columns beside Nina's
// panel and four without it. Registered features fill the slots.
GridLayout {
    id: home
    required property QtObject layout
    columns: layout.personaExpanded ? 3 : 4
    columnSpacing: Theme.gap
    rowSpacing: Theme.gap
    uniformCellWidths: true
    uniformCellHeights: true

    Slot { objectName: "slot.media.0"; label: qsTr("Media"); Layout.fillWidth: true; Layout.fillHeight: true }
    Slot { objectName: "slot.vehicle.0"; label: qsTr("Vehicle"); Layout.fillWidth: true; Layout.fillHeight: true }
    Repeater {
        model: 4
        Slot {
            required property int index
            objectName: "slot.context." + index
            label: qsTr("Context")
            Layout.fillWidth: true
            Layout.fillHeight: true
        }
    }
    // The fourth column's two cells take no card: it would go when Nina comes back.
    Repeater {
        model: 2
        Slot { visible: home.columns === 4; Layout.fillWidth: true; Layout.fillHeight: true }
    }
}
