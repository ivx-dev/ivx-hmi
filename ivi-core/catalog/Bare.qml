import QtQuick as Q

// Around a plugin's view with a look of its own, where that has two faces: nothing is drawn, and the one can take the other's place.
Q.Item {
    id: bare
    required property Q.Item content
    property var simple
    function take() {
        content.parent = bare
        content.anchors.fill = bare
    }
    Q.Component.onCompleted: take()
}
