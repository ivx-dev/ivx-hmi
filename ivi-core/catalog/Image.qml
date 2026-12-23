import QtQuick as Q

// A picture: from the plugin's own resources (qrc:), or as data: an address in the network is not loaded.
Q.Image {
    property string from
    source: /^(qrc:|data:image\/)/.test(from) ? from : ""
    width: Math.min(implicitWidth, parent ? (parent.room ?? parent.width) - x : implicitWidth)
    fillMode: Q.Image.PreserveAspectFit
    asynchronous: true
}
