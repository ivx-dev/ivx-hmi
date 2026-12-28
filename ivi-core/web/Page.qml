import QtQuick
import QtWebEngine
import IVX.Catalog

// A plugin's page as the content of its Frame. A card is as high as the page says; a page that is shown whole has all
// the room and scrolls by itself. When its process ends it is loaded again; the third time within a minute it stays away,
// and a person can start it again.
Content {
    id: content
    required property QtObject link      // WebPages.cpp PageLink
    required property QtObject profile
    required property url address
    required property string kind       // changes while it stands, of a page that moves (Registry::present)
    property string before: ""          // put into a finished page as it begins (WebPages.cpp)
    readonly property bool whole: kind === "full" || kind === "pane"
    onKindChanged: { seen = true; tell() }
    function leave() { anchors.fill = undefined }       // before another Frame takes it
    property bool listens: false
    property bool renewed: false                        // IVI Core ends its process itself (WebPages.cpp)
    property bool unseen: false                         // so ended while nobody saw it: loaded again when it is seen
    property var ends: []                               // of its process, ms, those of the last minute
    readonly property bool stopped: ends.length >= 3
    readonly property Item view: web                    // WebPages.cpp bounds what its process uses
    property int starts: 0                              // how often it began anew what plays in it, for the log (system-ui/README.md)
    readonly property double begun: link.begun
    onBegunChanged: if (begun > 0) ++starts
    // The car's dials (system-ui/Dials.h): whether both are the page's now, where in it the dial stands, and a move for it.
    readonly property bool dials: !stopped && link.dials
    readonly property point rest: stopped ? Qt.point(0, 0) : link.rest
    readonly property rect mark: stopped ? Qt.rect(0, 0, 0, 0) : link.mark
    function dial(which: string, by: int) {
        if (listens) web.runJavaScript("ivx.turned(" + link.text({dial: which, by: by}) + ")")
    }
    // Configure of a plugin, on the page of the settings: to its card there.
    property string asked: ""
    function point(name: string) {
        asked = name
        if (listens && asked !== "") web.runJavaScript("ivx.pointed(" + link.text({name: asked}) + ")"), asked = ""
    }
    function others() { if (listens) web.runJavaScript("ivx.others()") }     // on the same page: a plugin of this car changed (Registry.cpp)
    line: stopped ? qsTr("Its page has stopped") : link.line
    standIn: !stopped && link.standIn
    interactive: false
    over: !whole && !stopped && link.act !== ""
    act: Button {                                       // the Frame's, at the end of the line
        objectName: content.address.toString().split("/")[2] + ".act"
        icon: content.link.act
        enabled: !content.link.off
        visible: content.over
        width: Look.px(content.link.height > 1 ? 38 : 44)       // under what it plays a smaller one: at Home's end all of that is seen
        height: width
        onPressed: {
            if (content.link.act === "play") grown.restart()
            if (content.listens) web.runJavaScript("ivx.acted()")
        }
    }
    property bool seen: true
    contentHeight: stopped ? start.height : whole ? Math.max(link.height, 1) : web.height

    function tell() {
        if (listens) web.runJavaScript("ivx.told(" + link.text({state: model.state, available: model.available, link: model.link, typing: model.typing, folded: model.folded, room: model.room, view: model.view, mode: model.mode, seen: seen, kind: kind}) + ")")
    }
    Connections {
        target: content.model
        function onChanged() { content.tell() }
        function onHeard(name, data) { if (content.listens) web.runJavaScript("ivx.heard(" + content.link.text({name: name, data: data}) + ")") }
    }
    Connections {
        target: content.link
        function onReady() { content.listens = true; content.tell(); content.point(content.asked) }
        function onViewAsked(view) { content.model.askView(view) }
        function onCalled(id, operation, given) {
            if (!content.model.call(operation, given, (came, reply) => content.link.answered(id, came, came ? reply : {})))
                content.link.answered(id, false, {})
        }
    }
    // Where it is scrolled to is told by nobody. A page that has something going on is brought into view
    // as it grows and when a person comes back to it; where a person scrolls it, it stays, and cut off it is not seen.
    property int coming: 0          // so many looks more it counts as just come back
    Timer {
        running: content.over
        interval: 250
        repeat: true
        onTriggered: {
            const whole = content.link.seen(web), rests = content.link.rests(web)
            if (whole) content.coming = 0
            else if (content.coming > 0 && content.coming-- && rests && content.link.on && !content.link.pointed(web)) {
                content.coming = 0
                return content.link.bring(content.parent.parent)
            }
            if (content.seen === whole) return
            content.seen = whole
            content.tell()
        }
    }
    Timer {
        id: grown
        interval: 100       // Home has given the cards their places by then
        onTriggered: content.link.bring(content.parent.parent)
    }
    Button {
        id: start
        objectName: "page.start"
        visible: content.stopped
        text: qsTr("Start again")
        onPressed: { content.ends = []; web.reload() }
    }
    WebEngineView {
        id: web
        objectName: "page"
        visible: !content.stopped
        onVisibleChanged: {
            if (!visible) return
            content.coming = 8
            if (content.unseen) content.unseen = false, reload()
        }
        parent: content.contentItem
        width: content.width
        height: content.whole ? content.height : Math.max(content.link.height, 1)
        property real was: 0
        onHeightChanged: {
            if (content.over && height > was + 1) grown.restart()
            was = height
        }
        profile: content.profile
        backgroundColor: "transparent"
        // `shut`: calls between browsers and WebTransport reach nobody (WebPages.cpp, reach), so our own documents do not have
        // them. A host's frame is left as it is.
        userScripts.collection: [{name: "shut", sourceCode: "if (!/^http/.test(location.protocol)) for (const name of ['RTCPeerConnection', 'webkitRTCPeerConnection', 'WebTransport']) delete globalThis[name]",
            injectionPoint: WebEngineScript.DocumentCreation, worldId: WebEngineScript.MainWorld, runsOnSubFrames: true}].concat(content.before === "" ? [] : [
            {name: "before", sourceCode: content.before, injectionPoint: WebEngineScript.DocumentCreation, worldId: WebEngineScript.MainWorld}])
        url: content.address
        settings.javascriptCanOpenWindows: false
        settings.localStorageEnabled: content.before !== ""   // a finished page counts on it; the profile keeps it in memory only
        settings.pluginsEnabled: false
        settings.playbackRequiresUserGesture: false     // the Frame's button and the pane's return are the person's, and not the page's
        settings.showScrollBars: false
        settings.errorPageEnabled: false
        onContextMenuRequested: request => request.accepted = true
        onJavaScriptDialogRequested: request => { request.accepted = true; request.dialogReject() }
        onFileDialogRequested: request => { request.accepted = true; request.dialogReject() }
        onColorDialogRequested: request => { request.accepted = true; request.dialogReject() }
        onAuthenticationDialogRequested: request => { request.accepted = true; request.dialogReject() }
        onPermissionRequested: permission => permission.deny()
        onNewWindowRequested: request => content.link.refused(request.requestedUrl)     // and none is opened
        onNavigationRequested: request => {
            if (request.isMainFrame ? request.url.toString().split("#")[0] === content.address.toString() : content.link.framed(request.url)) return
            request.reject()
            content.link.refused(request.url)
        }
        onLoadingChanged: info => {
            if (info.status === WebEngineView.LoadStartedStatus) {
                content.listens = false
                content.link.dials = false
                content.link.mark = Qt.rect(0, 0, 0, 0)
                content.link.rest = Qt.point(0, 0)
            }
            if (info.status === WebEngineView.LoadFailedStatus) console.warn("the page did not load:", info.url, info.errorString)
        }
        onJavaScriptConsoleMessage: (level, message, number, source) => console.warn(source + ":" + number + ":", message)
        onRenderProcessTerminated: (status, code) => {
            content.listens = false
            if (content.renewed) {              // no fault of a page
                content.renewed = false
                // Not loaded again while nobody sees it: so loaded, the settings page stayed blank when it was shown on the car
                // (a test guest, 26 December 2026), and it would take again what the renewal freed. Seen, it is loaded.
                if (visible) return again.start()
                content.unseen = true
                return
            }
            const now = Date.now()
            content.ends = content.ends.filter(at => now - at < 60000).concat(now)
            console.warn("the page's process ended,", content.stopped ? "too often:" : "it is loaded again:", content.address, status, code)
            if (!content.stopped) again.start()
        }
    }
    Timer {
        id: again
        interval: 1000
        onTriggered: web.reload()
    }
}
