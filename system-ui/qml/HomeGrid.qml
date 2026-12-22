import QtQuick
import QtQuick.Layouts

// Home (prototype §2, mockup A): navigation spans both rows; media and vehicle on the
// top right; three contextual cards below. Registered features fill the slots.
GridLayout {
    columns: 4
    rows: 2
    columnSpacing: Theme.gap
    rowSpacing: Theme.gap

    Slot {
        objectName: "slot.navigation.0"
        label: qsTr("Navigation")
        Layout.rowSpan: 2
        Layout.fillHeight: true
        Layout.fillWidth: true
        Layout.preferredWidth: 3
    }
    Item {
        Layout.columnSpan: 3
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.preferredWidth: 6
        RowLayout {
            anchors.fill: parent
            spacing: Theme.gap
            Slot { objectName: "slot.media.0"; label: qsTr("Media"); Layout.fillWidth: true; Layout.fillHeight: true }
            Slot { objectName: "slot.vehicle.0"; label: qsTr("Vehicle"); Layout.fillWidth: true; Layout.fillHeight: true }
        }
    }
    Item {
        Layout.columnSpan: 3
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.preferredWidth: 6
        RowLayout {
            anchors.fill: parent
            spacing: Theme.gap
            Repeater {
                model: 3
                Slot {
                    required property int index
                    objectName: "slot.context." + index
                    label: qsTr("Context")
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                }
            }
        }
    }
}
