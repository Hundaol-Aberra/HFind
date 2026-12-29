import QtQuick
import QtWebEngine

// Google results rendered inside HFind's dark frosted card instead of an external browser.
Item {
    id: root
    property string query: ""
    readonly property url url: view.url
    readonly property bool loading: view.loading

    function searchUrl(q) {
        const trimmed = q.trim();
        if (/^https?:\/\//i.test(trimmed)) return trimmed;
        if (/^[a-zA-Z0-9-]+(\.[a-zA-Z0-9-]+)*\.(com|org|net|io|dev|edu|gov|ai|co|app|gg|xyz|me|info|tv)(\/.*)?$/i.test(trimmed))
            return "https://" + trimmed;
        return "https://www.google.com/search?hl=en&q=" + encodeURIComponent(trimmed);
    }

    onQueryChanged: if (query.length) view.url = searchUrl(query)

    Rectangle {
        anchors.fill: parent
        radius: 14
        color: Qt.rgba(0, 0, 1 / 255, 0.62)
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.10)
        clip: true

        WebEngineView {
            id: view
            anchors.fill: parent
            anchors.margins: 1
            backgroundColor: "#050608"
            settings.forceDarkMode: true
            settings.focusOnNavigationEnabled: false
            profile: WebEngineProfile {
                storageName: "hfind"
                offTheRecord: false
                httpCacheType: WebEngineProfile.DiskHttpCache
                persistentCookiesPolicy: WebEngineProfile.ForcePersistentCookies
            }
            // Keep links that would open new tabs inside the panel.
            onNewWindowRequested: request => view.url = request.requestedUrl
            Component.onCompleted: if (root.query.length) url = root.searchUrl(root.query)
        }

        // Thin loading bar along the top edge.
        Rectangle {
            anchors.top: parent.top
            anchors.left: parent.left
            height: 2
            width: parent.width * view.loadProgress / 100
            visible: view.loading
            color: Qt.rgba(1, 1, 1, 0.45)
        }
    }
}
