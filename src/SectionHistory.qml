import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ToolButton {
    id: root
    objectName: "sectionHistoryButton"
    readonly property bool opened: drawer.visible
    readonly property var entries: backend.recents[backend.mode] || []
    signal restore(string query, string result)
    signal dismissed()
    focusPolicy: Qt.NoFocus
    text: qsTr("History")
    Accessible.name: text
    hoverEnabled: true
    HoverHandler { cursorShape: Qt.PointingHandCursor }
    background: Rectangle {
        implicitHeight: 32; implicitWidth: 36
        radius: 7
        color: Qt.alpha(theme.foreground, root.hovered ? .15 : .07)
    }
    contentItem: Row {
        spacing: 6
        Canvas {
            width: 18; height: 18
            anchors.verticalCenter: parent.verticalCenter
            property color ink: theme.foreground
            onInkChanged: requestPaint()
            onPaint: {
                const c = getContext("2d")
                c.reset()
                c.strokeStyle = ink
                c.lineWidth = 1.5
                c.lineCap = c.lineJoin = "round"
                c.beginPath()
                c.arc(9, 9, 7, 3.6, 9.3)
                c.stroke()
                c.beginPath()
                c.moveTo(1.5, 2); c.lineTo(1.5, 6.5); c.lineTo(6, 6.5)
                c.moveTo(9, 5); c.lineTo(9, 9); c.lineTo(12, 11)
                c.stroke()
            }
        }
        Label {
            visible: root.Window.window.width > 500
            text: root.text
            color: theme.foreground
            anchors.verticalCenter: parent.verticalCenter
        }
    }
    function showHistory() {
        backend.flushRecent()
        drawer.open()
    }
    onClicked: showHistory()
    ToolTip.visible: hovered && !drawer.visible && Window.window.width <= 500
    ToolTip.text: text
    Connections {
        target: backend
        function onRecentsError() { root.ToolTip.show(qsTr("Could not save history"), 3000) }
    }

    Drawer {
        id: drawer
        objectName: "sectionHistoryDrawer"
        width: Math.min(350, root.Window.window.width * .9)
        height: root.Window.window.height
        interactive: visible
        background: Rectangle { color: theme.background }
        Overlay.modal: Rectangle { color: "#66000000" }
        onOpened: filter.forceActiveFocus()
        onClosed: { filter.clear(); root.dismissed() }
        function restoreAt(index) {
            const entry = results.model[index]
            if (!entry) return
            root.restore(entry.query, entry.result)
            close()
        }
        ColumnLayout {
            Shortcut {
                sequence: "Ctrl+H"
                enabled: drawer.visible && !confirm.visible
                onActivated: drawer.close()
            }
            anchors.fill: parent
            anchors.margins: 14
            spacing: 10
            RowLayout {
                Label {
                    Layout.fillWidth: true
                    text: backend.mode === "file" ? qsTr("File history") :
                          backend.mode === "calc" ? qsTr("Calculator history") : qsTr("Dictionary history")
                    font.pixelSize: 18
                    font.bold: true
                    color: theme.foreground
                }
                ToolButton {
                    text: "×"
                    Accessible.name: qsTr("Close")
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    onClicked: drawer.close()
                }
            }
            TextField {
                id: filter
                objectName: "recentFilter"
                Layout.fillWidth: true
                placeholderText: qsTr("Search history")
                background: Rectangle { radius: 7; color: Qt.alpha(theme.foreground,.1) }
                color: theme.foreground
                placeholderTextColor: Qt.alpha(theme.foreground,.65)
                onAccepted: drawer.restoreAt(results.currentIndex)
                Keys.onDownPressed: results.incrementCurrentIndex()
                Keys.onUpPressed: results.decrementCurrentIndex()
            }
            ListView {
                id: results
                SmoothWheel { view: results }
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 4
                model: root.entries.filter(item => (item.query + " " + item.result).toLowerCase().includes(filter.text.toLowerCase()))
                onModelChanged: currentIndex = count ? 0 : -1
                ScrollBar.vertical: ScrollBar {}
                Label {
                    visible: !results.count
                    text: filter.text ? qsTr("No matches") : qsTr("No history yet")
                    color: Qt.alpha(theme.foreground, .7)
                }
                delegate: Rectangle {
                    id: row
                    required property var modelData
                    required property int index
                    width: results.width - 6
                    height: Math.max(56, labels.implicitHeight + 14)
                    radius: 8
                    color: ListView.isCurrentItem ? Qt.alpha(theme.accent, .15) :
                           open.hovered ? Qt.alpha(theme.foreground, .09) : "transparent"
                    AbstractButton {
                        id: open
                        objectName: "restoreRecent"
                        width: parent.width - 36; height: parent.height
                        hoverEnabled: true
                        topPadding: (height - labels.implicitHeight)/2
                        leftPadding: 10
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        onClicked: drawer.restoreAt(row.index)
                        contentItem: Column {
                            id: labels
                            spacing: 4
                            Label {
                                width: parent.width
                                text: row.modelData.query
                                textFormat: Text.PlainText
                                color: theme.foreground
                                elide: Text.ElideMiddle
                                font.weight: Font.DemiBold
                            }
                            Label {
                                width: parent.width
                                text: (backend.mode === "calc" ? "= " : "") + row.modelData.result
                                textFormat: Text.PlainText
                                color: Qt.alpha(theme.foreground, .72)
                                elide: backend.mode === "file" ? Text.ElideMiddle : Text.ElideRight
                            }
                        }
                    }
                    ToolButton {
                        objectName: "removeRecent"
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        width: 34; height: 34
                        text: "×"
                        Accessible.name: qsTr("Remove from history")
                        ToolTip.text: Accessible.name
                        ToolTip.visible: hovered
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        onClicked: backend.removeRecent(row.modelData.query)
                    }
                }
            }
            Button {
                visible: root.entries.length > 0
                text: qsTr("Clear history")
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                onClicked: confirm.open()
            }
        }
        Dialog {
            id: confirm
            modal: true
            anchors.centerIn: parent
            title: qsTr("Clear this history?")
            standardButtons: Dialog.Yes | Dialog.No
            onAccepted: backend.removeRecent("")
        }
    }
}
