import QtQuick as Q
import IVX.Catalog.Native as N

// A phone's own picture (Android Auto, later CarPlay): the frames of its plugin's frame socket, fitted in, never
// stretched; a touch on it goes back to the phone. Only in a full face: in a card or a simple face it does not connect
// and shows nothing (AA-T01). The rules are at the top of ivi-core/ProjectionSurface.h.
Q.Item {
    id: projection
    property alias socket: surface.socket           // the plugin's frame socket (its bridge's)
    property alias generation: surface.generation   // the session's, from the plugin's state; 0: none, nothing shown
    readonly property alias showing: surface.showing     // a frame of this generation is shown
    readonly property alias picture: surface.picture     // its size in pixels, as the phone gives it
    implicitWidth: Look.px(320)
    implicitHeight: width * 5 / 16                  // 1280 by 400, until the plugin says otherwise

    N.ProjectionSurface {
        id: surface
        objectName: projection.objectName === "" ? "" : projection.objectName + ".surface"
        anchors.fill: parent
    }
}
