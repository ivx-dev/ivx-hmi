import QtQuick

// Home, Nina Live's page: a column of cards that scrolls under the tabs. PresentationHost puts the
// cards in and gives them their places (HomeColumn.h).
Item {
    id: home
    required property QtObject host

    Flickable {
        id: page
        objectName: "home.page"
        anchors.fill: parent
        contentWidth: width
        contentHeight: cards.height
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        Item {
            id: cards
            objectName: "home.cards"
            width: page.width
        }
        Rectangle {  // where the right dial stands: Live's outline of a card that is pointed at (side.html, .pointed)
            id: mark
            objectName: "home.mark"
            readonly property Item card: home.host.marked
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
            function show() {  // the page follows it
                if (card) page.contentY = Math.min(Math.max(page.contentY, card.y + card.height - page.height), card.y)
            }
        }
    }
    Rectangle {
        objectName: "home.bar"
        visible: page.contentHeight > page.height
        anchors.left: page.right
        anchors.leftMargin: 1
        width: Theme.px(6)
        radius: Theme.px(3)
        color: "#2effffff"
        y: page.height * page.visibleArea.yPosition
        height: page.height * page.visibleArea.heightRatio
    }
}
