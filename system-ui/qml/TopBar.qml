import QtQuick
import QtQuick.Layouts

// The tabs of Nina Live (side.html, nav): Home, which stays where it is, then one per plugin and Settings as the last, in a
// row that scrolls sideways and fades at an edge where more are that way. At the right end the time and, while Nina is small, her orb.
// A plugin with views opens in place into a long ellipse with a button for each (ivx-docs IVX-HMI-BAR), one at a time.
Rectangle {
    id: bar
    required property QtObject host
    required property QtObject features
    required property QtObject layout
    required property QtObject persona  // PersonaComponent, or null without one
    // The ellipse of a launcher with views opens at once, without movement (IVX-HMI-BAR §2). Nothing in the System UI asks for it yet.
    property bool reducedMotion: false
    // What is shown, or about to be: an ellipse opens at the press, before L8 has applied it.
    readonly property string shown: host.pending !== "" ? host.pending : host.active

    color: Theme.background

    component Tab: Rectangle {
        id: tab
        property string text
        property string icon
        property bool current
        property bool open      // it has the left pane, seen or folded away
        // Its views (IVX-HMI-BAR): pressed, it widens to the right into a long ellipse with a button for each, after its own
        // icon and name. Without views it is a plain tab.
        property var views: []
        property string defaultView     // it has no page of its own: a press opens this view, and its name is the ellipse's title
        property string fullPresentation
        property string shown           // the presentation shown, or about to be
        property string seen            // which of its views its page shows
        property bool still             // no movement
        readonly property bool expanded: views.length > 0 && (shown === fullPresentation || views.some(v => v.presentation === shown))
        // Its own page is shown: its icon and name are lit as one of the buttons.
        readonly property bool lit: expanded && defaultView === "" && shown === fullPresentation && seen === ""
        readonly property bool plain: views.length === 0
        readonly property int inner: Theme.px(26.4)     // the buttons inside the ellipse, 33 in a pill of 42
        readonly property int inset: Math.floor((implicitHeight - inner) / 2)
        property real opened: expanded ? more.implicitWidth : 0
        Behavior on opened {
            enabled: !tab.still
            NumberAnimation { duration: 280; easing.type: Easing.OutCubic }
        }
        signal clicked
        signal chosen(var view)
        implicitWidth: own.width + 2 * inset + opened
        implicitHeight: 2 * Math.round(Theme.px(17))    // whole pixels: Home and the row are placed by two layouts
        radius: height / 2
        clip: !plain
        color: plain ? (current ? Theme.accent : Theme.surface) : expanded ? Theme.accentFaint : Theme.surface
        border { width: open || expanded ? Theme.px(1.5) : 0; color: Theme.accent }
        MouseArea { anchors.fill: parent; onClicked: tab.clicked() }
        Rectangle {
            id: own
            objectName: tab.objectName + ".self"
            x: tab.inset
            anchors.verticalCenter: parent.verticalCenter
            width: content.implicitWidth + 2 * (Theme.px(12) - tab.inset)
            height: tab.inner
            radius: height / 2
            color: tab.lit ? Theme.accent : Theme.clear
            Row {
                id: content
                anchors.centerIn: parent
                spacing: Theme.px(6)
                Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    width: Theme.px(18)
                    height: Theme.px(18)
                    name: tab.icon
                    color: label.color
                }
                Text {
                    id: label
                    anchors.verticalCenter: parent.verticalCenter
                    text: tab.text
                    textFormat: Text.PlainText
                    // on the accent: its own colour, semibold (4.27:1); else the text, on a tab's fill (muted would be 4.1:1 there)
                    readonly property bool onAccent: tab.plain ? tab.current : tab.lit
                    color: onAccent ? Theme.accentText : Theme.text
                    font.pixelSize: Theme.px(14)
                    font.weight: onAccent ? Font.DemiBold : Font.Normal
                    // as wide as its words in their normal weight, whichever it is drawn in: semibold moves nothing in the bar
                    width: labelPlace.implicitWidth
                    horizontalAlignment: Text.AlignHCenter
                    Text { id: labelPlace; visible: false; text: label.text; textFormat: Text.PlainText; font.pixelSize: label.font.pixelSize }
                }
            }
        }
        Row {
            id: more
            objectName: tab.objectName + ".views"
            visible: tab.opened > 0
            anchors.left: own.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.px(3)
            Rectangle {     // a title, set off from its views by a thin line
                visible: tab.defaultView !== ""
                anchors.verticalCenter: parent.verticalCenter
                width: Theme.px(1)
                height: Theme.px(16)
                color: Theme.accentLine
            }
            Repeater {
                model: tab.views
                Rectangle {
                    id: button
                    required property var modelData
                    readonly property bool lit: modelData.presentation === tab.shown && (modelData.presentation !== tab.fullPresentation || modelData.view === tab.seen)
                    objectName: tab.objectName + "." + modelData.id
                    anchors.verticalCenter: parent.verticalCenter
                    width: inside.implicitWidth + 2 * Theme.px(9)
                    height: tab.inner
                    radius: height / 2
                    color: lit ? Theme.accent : Theme.clear
                    Row {
                        id: inside
                        anchors.centerIn: parent
                        spacing: Theme.px(5)
                        Icon {
                            anchors.verticalCenter: parent.verticalCenter
                            width: Theme.px(15)
                            height: Theme.px(15)
                            name: button.modelData.icon
                            color: called.color
                        }
                        Text {
                            id: called
                            anchors.verticalCenter: parent.verticalCenter
                            text: button.modelData.name
                            textFormat: Text.PlainText
                            color: button.lit ? Theme.accentText : Theme.text
                            font.pixelSize: Theme.px(13)
                            font.weight: button.lit ? Font.DemiBold : Font.Normal
                            width: calledPlace.implicitWidth     // as the tab's label
                            horizontalAlignment: Text.AlignHCenter
                            Text { id: calledPlace; visible: false; text: called.text; textFormat: Text.PlainText; font.pixelSize: called.font.pixelSize }
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        enabled: tab.expanded
                        onClicked: tab.chosen(button.modelData)
                    }
                }
            }
        }
    }
    component Fade: Rectangle {
        property bool toLeft
        width: Theme.px(40)
        height: parent.height
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: toLeft ? 0 : 1; color: Theme.background }
            GradientStop { position: toLeft ? 1 : 0; color: Theme.clear }
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.gap
        anchors.rightMargin: Theme.gap
        spacing: Theme.px(12)

        Tab {
            objectName: "launcher.home"
            Layout.rightMargin: Theme.px(4) - parent.spacing    // to the next as the others among themselves
            icon: "home"
            text: qsTr("Home")
            current: bar.host.mode === "home"
            onCurrentChanged: if (current) row.contentX = 0
            onClicked: bar.host.home("launcher")
        }
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Flickable {
                id: row
                objectName: "launchers"
                anchors.fill: parent
                contentWidth: tabs.width
                contentHeight: height
                flickableDirection: Flickable.HorizontalFlick
                boundsBehavior: Flickable.StopAtBounds
                clip: true
                function show(tab: Item) {
                    contentX = Math.max(0, Math.min(tab.x, Math.max(contentX, tab.x + tab.width - width)))
                }
                Row {
                    id: tabs
                    height: parent.height
                    spacing: Theme.px(4)
                    Repeater {
                        model: bar.features
                        Tab {
                            required property string featureId
                            required property string name
                            required property bool launcher
                            required fullPresentation
                            required views
                            required defaultView
                            required property var model  // its `state` and `icon` roles: an Item has a `state` of its own
                            objectName: "launcher." + featureId
                            anchors.verticalCenter: parent?.verticalCenter
                            visible: launcher && fullPresentation !== ""
                            icon: model.icon || "app"
                            // The reason is Core's, for the log; a press tries again.
                            text: model.state === "Failed" ? qsTr("%1: failed").arg(name) : name
                            // Highlight only what L8 confirms as applied; a pending selection is dimmed.
                            current: bar.host.active === fullPresentation
                            open: bar.host.pane === featureId
                            opacity: bar.host.pending === fullPresentation ? 0.5 : 1
                            onCurrentChanged: if (current) row.show(this)
                            shown: bar.shown
                            seen: bar.host.views[featureId] ?? ""
                            still: bar.reducedMotion
                            onWidthChanged: if (expanded) row.show(this)    // as it opens, all of it is brought into view
                            onClicked: bar.host.select(fullPresentation, "launcher")
                            onChosen: view => bar.host.select(view.presentation, "launcher", view.view)
                        }
                    }
                    Tab {
                        objectName: "launcher.settings"
                        anchors.verticalCenter: parent.verticalCenter
                        icon: "settings"
                        text: qsTr("Settings")
                        current: bar.host.mode === "settings"
                        onCurrentChanged: if (current) row.show(this)
                        onClicked: bar.host.settings("", "launcher")
                    }
                }
            }
            Fade { objectName: "launchers.left"; toLeft: true; visible: row.contentX > 1 }
            Fade {
                objectName: "launchers.right"
                anchors.right: parent.right
                visible: row.contentX < row.contentWidth - row.width - 1
            }
        }
        Text {
            objectName: "nina.away"
            visible: orb.visible && orb.mood === "away"
            text: qsTr("Nina is away")
            color: Theme.muted
            font.pixelSize: Theme.px(14)
        }
        Orb {
            id: orb
            objectName: "orb"
            visible: !bar.layout.personaExpanded
            mood: bar.persona?.mood ?? ""
            onClicked: bar.host.restore()
        }
        Text {
            id: clock
            objectName: "clock"
            color: Theme.text
            font.pixelSize: Theme.px(16)
            text: Qt.formatTime(new Date(), "hh:mm")
            Timer {
                interval: 10000; running: true; repeat: true
                onTriggered: clock.text = Qt.formatTime(new Date(), "hh:mm")
            }
        }
    }
}
