import QtQuick
import QtQuick.Layouts

// The tabs of Nina Live (side.html, nav): Home, which stays where it is, then one per plugin and Settings as the last, in a
// row that scrolls sideways and fades at an edge where more are that way. At the right end the time and, while Nina is small, her orb.
// A plugin with a menu opens in place into a long ellipse, one level of its tree at a time with breadcrumbs (ivx-docs IVX-HMI-VIEW),
// one at a time; while it is open the other launchers show their icons alone.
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
    // Whose menu is open: the other launchers show their icons alone (IVX-HMI-VIEW §4).
    property string menuOpen
    // Whether what is up in the middle has a menu: then it is that one's, and else the left window's.
    readonly property bool middleMenu: settings.menuOfMiddle || Array.from(tabs.children).some(tab => tab.menuOfMiddle === true)

    color: Theme.background
    onWidthChanged: { row.kept = true; Qt.callLater(row.keep) }     // another layout: what is open is in sight in it

    component Tab: Rectangle {
        id: tab
        property string text
        property string icon
        property bool current
        property bool open      // it has the left pane, seen or folded away
        property bool aside     // the left window shows it, and nothing in the middle has a menu
        property bool compact   // another's menu is open: its icon alone (IVX-HMI-VIEW §4)
        property bool stands: true  // it has a place in the bar; a page that is a node of another's menu has none, and is marked there
        visible: stands
        // Its menu, a tree (IVX-HMI-VIEW): pressed, it widens to the right into a long ellipse with the nodes of one level, the
        // levels passed before them as breadcrumbs. Each node is {id, name, icon, presentation, view, parent, card, items}, depth
        // first. Without nodes it is a plain tab.
        property var views: []
        property string defaultView     // it has no page of its own: what a press opens
        property string fullPresentation
        property string shown           // the presentation shown, or about to be
        property string seen            // the node its page shows, by its path
        property bool still             // no movement
        // Where the person is in its tree, by a node's key (its path; another's page in it: the path under, and its id).
        property string at
        readonly property bool plain: views.length === 0
        function keyOf(v) { return v.view !== "" ? v.view : (v.parent !== "" ? v.parent + "/" : "") + v.id }
        function node(key) { return views.find(v => keyOf(v) === key) }
        // What going to a node shows: it, if it has a page, else the first node below it with one; the root, its own page or the default view.
        function opening(key) {
            if (key === "") return defaultView
            const n = node(key)
            if (!n || n.card) return key
            const below = views.find(v => keyOf(v).startsWith(key + "/") && v.card)
            return below ? keyOf(below) : defaultView
        }
        // The key of what is shown, if it is of this tree; else null. In the left window it is its own page.
        readonly property var middle: shown === fullPresentation ? seen
            : (views.find(v => v.view === "" && v.presentation === shown) ? keyOf(views.find(v => v.view === "" && v.presentation === shown)) : null)
        readonly property bool menuOfMiddle: !plain && middle !== null
        readonly property var showing: middle !== null ? middle : aside ? seen : null
        // What is shown from elsewhere (Nina's word, a card) moves the place in the tree to it, and opens the menu.
        onShowingChanged: {
            if (showing === null) return
            if (opening(at) !== showing) at = showing
        }
        readonly property bool expanded: !plain && showing !== null
        // The level whose nodes stand in the ellipse: the node it is at if nodes are under it, else the one it is under.
        readonly property string level: { const n = node(at); return !n ? "" : n.items ? at : n.parent }
        readonly property var items: views.filter(v => v.parent === level)
        readonly property var crumbs: level === "" ? [] : level.split("/").map((_, i, all) => node(all.slice(0, i + 1).join("/"))).filter(n => n)
        // Its own page is shown: its icon and name are lit as one of the buttons.
        readonly property bool lit: expanded && defaultView === "" && showing === ""
        // What is marked in it: its own button or the node that is lit, null for nothing; and the same by its level and key, which stay
        // when the nodes are drawn anew ("" for nothing).
        property Item litNode
        readonly property Item mark: !stands ? null : (plain ? current : lit) ? own : expanded ? litNode : null
        readonly property string marks: !stands ? "" : plain ? (current ? "/" : "") : showing !== null ? level + "/" + showing : ""
        readonly property int inner: Theme.px(26.4)     // the buttons inside the ellipse, 33 in a pill of 42
        readonly property int inset: Math.floor((implicitHeight - inner) / 2)
        property real opened: expanded ? more.implicitWidth : 0
        Behavior on opened {
            enabled: !tab.still
            NumberAnimation { duration: 280; easing.type: Easing.OutCubic }
        }
        signal clicked
        signal chosen(var view)
        // Its own button: closed, it opens the menu at the root; deeper, back to the root; there it is where it leads, and nothing
        // changes: while its page is up its button is lit and its menu open.
        function press() {
            if (plain) return clicked()
            if (expanded && at === "") return
            at = ""
            clicked()
        }
        function go(v) {
            at = keyOf(v)
            chosen(v)
        }
        implicitWidth: own.width + 2 * inset + opened
        implicitHeight: 2 * Math.round(Theme.px(17))    // whole pixels: Home and the row are placed by two layouts
        radius: height / 2
        clip: !plain
        color: plain ? (current ? Theme.accent : Theme.surface) : expanded ? Theme.accentFaint : (showing !== null ? Theme.accentFaint : Theme.surface)
        border { width: open || expanded ? Theme.px(1.5) : 0; color: Theme.accent }
        MouseArea { anchors.fill: parent; onClicked: tab.press() }
        Rectangle {
            id: own
            objectName: tab.objectName + ".self"
            x: tab.inset
            anchors.verticalCenter: parent.verticalCenter
            width: content.implicitWidth + 2 * ((tab.compact ? Theme.px(7) : Theme.px(12)) - tab.inset)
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
                    objectName: tab.objectName + ".name"
                    visible: !tab.compact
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
            Repeater {      // the levels passed, each a way back to it
                model: tab.crumbs
                Row {
                    id: crumb
                    required property var modelData
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Theme.px(3)
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "\u203A"
                        color: Theme.muted
                        font.pixelSize: Theme.px(14)
                    }
                    Node {
                        owner: tab
                        objectName: tab.objectName + ".crumb." + crumb.modelData.id
                        modelData: crumb.modelData
                        lit: tab.showing === tab.keyOf(crumb.modelData)
                    }
                }
            }
            Rectangle {     // the level's nodes set off by a thin line
                anchors.verticalCenter: parent.verticalCenter
                width: Theme.px(1)
                height: Theme.px(16)
                color: Theme.accentLine
            }
            Repeater {
                model: tab.items
                Node {
                    owner: tab
                    readonly property string key: tab.keyOf(modelData)
                    objectName: tab.objectName + "." + modelData.id
                    lit: tab.showing !== null && (tab.showing === key || tab.showing.startsWith(key + "/"))
                    more: modelData.items
                }
            }
        }
    }
    component Node: Rectangle {
        id: button
        required property Item owner
        required property var modelData
        property bool lit
        property bool more      // nodes are under it: a mark after its name
        anchors.verticalCenter: parent?.verticalCenter
        width: inside.implicitWidth + 2 * Theme.px(9)
        height: button.owner.inner
        radius: height / 2
        color: lit ? Theme.accent : Theme.clear
        function tell() { if (lit) owner.litNode = this; else if (owner.litNode === this) owner.litNode = null }
        onLitChanged: tell()
        Component.onCompleted: tell()
        Row {
            id: inside
            anchors.centerIn: parent
            spacing: Theme.px(5)
            Icon {
                visible: (button.modelData.icon ?? "") !== ""
                anchors.verticalCenter: parent.verticalCenter
                width: Theme.px(15)
                height: Theme.px(15)
                name: button.modelData.icon ?? ""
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
            Text {
                visible: button.more
                anchors.verticalCenter: parent.verticalCenter
                text: "\u25BE"
                color: button.lit ? Theme.accentText : Theme.muted
                font.pixelSize: Theme.px(10)
            }
        }
        MouseArea {
            anchors.fill: parent
            enabled: button.owner.expanded
            onClicked: button.owner.go(button.modelData)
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
            compact: bar.menuOpen !== ""
            icon: "home"
            text: qsTr("Home")
            current: bar.host.mode === "home"
            onCurrentChanged: if (current) row.home()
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
                // What is marked is kept in sight: by every change of page, whoever asked for it, and by every change of the places
                // and the room, until the person moves the row by hand.
                property Item newest    // the tab whose mark changed last: the middle and the left window may have one each
                readonly property Item followed: newest?.mark ? newest : Array.from(tabs.children).find(tab => tab.mark) ?? null
                property bool kept: true
                // Where it is: its tab and, in that, the mark; and the room there is.
                readonly property var place: followed ? [followed.x, followed.width, across(followed.mark), followed.mark.width, width, contentWidth] : []
                function across(item: Item): real {
                    let x = 0
                    for (let i = item; i && i !== tabs; i = i.parent) x += i.x
                    return x
                }
                function follow(tab: Item) {
                    newest = tab
                    kept = true
                    Qt.callLater(keep)
                }
                function home() {
                    contentX = 0
                    kept = true
                    Qt.callLater(keep)
                }
                // Moved as little as shows all of the tab, or its beginning if it is longer than the room; then the mark, clear of the fades.
                function keep() {
                    if (!kept || !followed) return
                    const shows = (from, size, at) => Math.min(from, Math.max(at, from + size - width))
                    const [tabX, tabWidth, markX, markWidth] = place
                    const clear = Math.max(0, Math.min(Theme.px(40), (width - markWidth) / 2))
                    const at = shows(markX - clear, markWidth + 2 * clear, shows(tabX, tabWidth, contentX))
                    contentX = Math.max(0, Math.min(at, contentWidth - width))
                }
                onPlaceChanged: Qt.callLater(keep)
                onMovementStarted: kept = false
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
                            stands: launcher && fullPresentation !== ""
                            icon: model.icon || "app"
                            // The reason is Core's, for the log; a press tries again.
                            text: model.state === "Failed" ? qsTr("%1: failed").arg(name) : name
                            // Highlight only what L8 confirms as applied; a pending selection is dimmed.
                            current: bar.host.active === fullPresentation
                            open: bar.host.pane === featureId
                            aside: open && bar.layout.paneShown && !bar.middleMenu
                            opacity: bar.host.pending === fullPresentation ? 0.5 : 1
                            onMarksChanged: if (marks !== "") row.follow(this)
                            shown: bar.shown
                            seen: bar.host.views[featureId] ?? ""
                            still: bar.reducedMotion
                            compact: bar.menuOpen !== "" && bar.menuOpen !== featureId
                            onExpandedChanged: if (expanded && launcher) bar.menuOpen = featureId; else if (bar.menuOpen === featureId) bar.menuOpen = ""
                            onClicked: bar.host.select(fullPresentation, "launcher", "")
                            onChosen: view => bar.host.select(view.presentation, "launcher", view.view)
                        }
                    }
                    Tab {
                        id: settings
                        objectName: "launcher.settings"
                        anchors.verticalCenter: parent.verticalCenter
                        // Its menu is of the plugin whose page the settings are: Nina, Plugins, System.
                        readonly property var menu: bar.features.settings
                        views: menu.views ?? []
                        defaultView: menu.defaultView ?? ""
                        fullPresentation: "settings"
                        shown: bar.shown
                        seen: bar.host.views[menu.feature] ?? ""
                        still: bar.reducedMotion
                        // A plugin's page that was opened from its settings: this is the way back to them, and says so.
                        readonly property bool back: bar.host.settingsOf !== ""
                        compact: bar.menuOpen !== "" && bar.menuOpen !== "settings" && !back
                        onExpandedChanged: if (expanded) bar.menuOpen = "settings"; else if (bar.menuOpen === "settings") bar.menuOpen = ""
                        onMarksChanged: if (marks !== "") row.follow(this)
                        onChosen: view => bar.host.settingsView(view.view)
                        icon: back ? "back" : "settings"
                        text: qsTr("Settings")
                        current: bar.host.mode === "settings"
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
