import QtQuick
import QtWebEngine
import IVX.Catalog

// A plugin's page as the content of its Frame. A card is as high as the page says; a page that is shown whole has all
// the room and scrolls by itself.
Content {
    id: content
    required property QtObject link      // WebPages.cpp PageLink
    required property QtObject profile
    required property url address
    required property bool whole
    property bool listens: false
    line: link.line
    standIn: link.standIn
    interactive: false
    contentHeight: whole ? Math.max(link.height, 1) : web.height

    function tell() {
        if (listens) web.runJavaScript("ivx.told(" + link.text({state: model.state, available: model.available, link: model.link}) + ")")
    }
    Connections {
        target: content.model
        function onChanged() { content.tell() }
    }
    Connections {
        target: content.link
        function onReady() { content.listens = true; content.tell() }
        function onCalled(id, operation, given) {
            if (!content.model.call(operation, given, (came, reply) => content.link.answered(id, came, came ? reply : {})))
                content.link.answered(id, false, {})
        }
    }
    WebEngineView {
        id: web
        objectName: "page"
        parent: content.contentItem
        width: content.width
        height: content.whole ? content.height : Math.max(content.link.height, 1)
        profile: content.profile
        backgroundColor: "transparent"
        url: content.address
        settings.javascriptCanOpenWindows: false
        settings.localStorageEnabled: false
        settings.pluginsEnabled: false
        settings.showScrollBars: false
        settings.errorPageEnabled: false
        onContextMenuRequested: request => request.accepted = true
        onJavaScriptDialogRequested: request => { request.accepted = true; request.dialogReject() }
        onNavigationRequested: request => { if (request.url.toString().split("#")[0] !== content.address.toString()) request.reject() }
        onLoadingChanged: info => {
            if (info.status === WebEngineView.LoadStartedStatus) content.listens = false
            if (info.status === WebEngineView.LoadFailedStatus) console.warn("the page did not load:", info.url, info.errorString)
        }
        onJavaScriptConsoleMessage: (level, message, number, source) => console.warn(source + ":" + number + ":", message)
        onRenderProcessTerminated: (status, code) => {
            console.warn("the page's process ended, it is loaded again:", content.address, status, code)
            content.listens = false
            again.start()
        }
    }
    Timer {
        id: again
        interval: 1000
        onTriggered: web.reload()
    }
}
