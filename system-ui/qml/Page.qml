import QtQuick

// A page of Nina Live (side.html, .page): a column of cards that scrolls under the tabs. PresentationHost
// puts the plugins' cards in, under what is written here, and gives all of them their places (HomeColumn.h).
Item {
    id: page
    default property alias own: cards.data
    // Live's outline of a card that is pointed at (.pointed, .configure); the page follows it. `marked`: where
    // the right dial stands. `point`: the card that Configure leads to, for a moment.
    property rect marked
    property bool whole: false      // one page that scrolls by itself has all the room (PresentationHost::arrange)
    function point(card: Item) {
        mark.pointed = card
        mark.show()
        moment.restart()
    }
    function toTop() { scroll.contentY = 0 }

    Flickable {
        id: scroll
        objectName: page.objectName + ".page"
        anchors.fill: parent
        contentWidth: width
        contentHeight: cards.height
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        Item {
            id: cards
            objectName: page.objectName + ".cards"
            width: scroll.width
        }
        Rectangle {
            id: mark
            objectName: page.objectName + ".mark"
            property Item pointed: null
            readonly property rect at: page.marked.width > 0 || !pointed ? page.marked : Qt.rect(pointed.x, pointed.y, pointed.width * pointed.scale, pointed.height * pointed.scale)
            visible: at.width > 0
            x: at.x
            y: at.y
            width: at.width
            height: at.height
            color: "transparent"
            radius: Theme.px(14)
            border { color: "#f2e87a54"; width: Theme.px(2) }
            onAtChanged: show()
            function show() {
                if (at.width > 0) scroll.contentY = Math.min(Math.max(scroll.contentY, at.y + at.height - scroll.height), Math.max(at.y, 0))
            }
            Timer { id: moment; interval: 1800; onTriggered: mark.pointed = null }
        }
    }
    Rectangle {
        objectName: page.objectName + ".bar"
        visible: scroll.contentHeight > scroll.height
        anchors.left: scroll.right
        anchors.leftMargin: 1
        width: Theme.px(6)
        radius: Theme.px(3)
        color: "#2effffff"
        y: scroll.height * scroll.visibleArea.yPosition
        height: scroll.height * scroll.visibleArea.heightRatio
    }
}
