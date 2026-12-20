import QtQuick
Window {
    width: 1280; height: 400; visible: true
    property string shown: label.text
    Text { id: label; anchors.centerIn: parent; text: nativeStatus }
}
