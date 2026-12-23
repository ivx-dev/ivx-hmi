import QtQuick

// A page of Nina Live (side.html, .page): a column of cards that scrolls under the tabs. PresentationHost
// puts the plugins' cards in, under what is written here, and gives all of them their places (HomeColumn.h).
Item {
    id: page
    default property alias own: cards.data
    // Live's outline of a card that is pointed at (.pointed, .configure); the page follows it. `marked`: where
    // the right dial stands. `point`: the card that Configure leads to, for a moment.
    property Item marked: null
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
            readonly property Item card: page.marked ?? pointed
            visible: card !== null
            x: card?.x ?? 0
            y: card?.y ?? 0
            width: card?.width ?? 0
            height: card?.height ?? 0
            color: "transparent"
            radius: Theme.px(14)
            border { color: "#f2e87a54"; width: Theme.px(2) }
            onYChanged: show()
            onCardChanged: show()
            function show() {
                if (card) scroll.contentY = Math.min(Math.max(scroll.contentY, card.y + card.height - scroll.height), card.y)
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
