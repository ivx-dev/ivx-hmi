import QtQuick

// Home, Nina Live's page: a column of cards that scrolls under the tabs. PresentationHost puts the
// cards in and gives them their places (HomeColumn.h).
Item {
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
