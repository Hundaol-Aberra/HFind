import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Dialogs as Dialogs

Item {
    id: root
    signal back()
    Shortcut { sequence: "Ctrl+H"; enabled: root.visible && !root.previewOpen && !drawer.visible; onActivated: drawer.open() }
    readonly property bool previewOpen: viewer.visible || captureMenu.visible || drawer.visible
    Popup {
        id: viewer
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: parent.width - 40
        height: parent.height - 40
        padding: 14
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        background: Rectangle {
            radius: 12
            color: theme.background
            border.color: Qt.alpha(root.ink, .22)
        }
        onClosed: { fullImage.source = ""; editor.forceActiveFocus() }
        contentItem: ColumnLayout {
            RowLayout {
                Label {
                    id: imageTitle
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    elide: Text.ElideMiddle
                    color: root.ink
                    font.weight: Font.DemiBold
                }
                IconButton { glyph: "close"; hint: qsTr("Close"); onClicked: viewer.close() }
            }
            Image {
                id: fullImage
                cache: false
                objectName: "fullImage"
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 0
                Layout.minimumHeight: 0
                sourceSize: Qt.size(1600, 1200)
                asynchronous: true
                fillMode: Image.PreserveAspectFit
            }
        }
    }
    required property Item bar
    readonly property real barHeight: composer.height
    readonly property string draft: editor.text
    readonly property color ink: theme.foreground
    readonly property color muted: Qt.alpha(ink, .72)
    readonly property color soft: Qt.alpha(ink, .10)
    readonly property bool empty: !backend.messages.length
    property string notice: ""
    function tell(message) { notice = message; timeout.restart() }
    function selectQuery() { editor.forceActiveFocus(); editor.selectAll() }
    function enter(text) {
        notice = ""
        editor.text = text
        editor.cursorPosition = editor.length
        editor.forceActiveFocus()
        Qt.callLater(() => chat.positionViewAtEnd())
    }
    function capture(region) {
        captureMenu.close()
        root.Window.window.hide()
        backend.captureScreen(region)
    }
    function send() {
        if (!editor.text.trim() || backend.thinking) return
        backend.search("hai " + editor.text)
        backend.activate(0)
    }
    function add(urls) {
        for (const url of urls)
            if (!backend.attach(url)) tell(qsTr("Could not attach file"))
        editor.forceActiveFocus()
    }
    Timer { id: timeout; interval: 3500; onTriggered: root.notice = "" }
    Connections {
        target: backend
        function onCaptureFinished(failed) {
            const window = root.Window.window
            window.show()
            window.requestActivate()
            editor.forceActiveFocus()
            if (failed) root.tell(qsTr("Screen capture failed"))
        }
        function onSubmitted() { root.enter("") }
        function onChatChanged() { Qt.callLater(() => chat.positionViewAtEnd()) }
        function onHistoryError() { root.tell(qsTr("Could not save chat")) }
    }
    component WindowDrag: DragHandler {
        target: null
        acceptedButtons: Qt.LeftButton
        onActiveChanged: if (active) root.Window.window.startSystemMove()
    }
    component HandCursor: HoverHandler {
        enabled: parent && parent.enabled
        cursorShape: Qt.PointingHandCursor
    }
    component IconButton: AbstractButton {
        id: icon
        HandCursor {}
        required property string glyph
        required property string hint
        property color tint: root.ink
        property color fill: "transparent"
        implicitWidth: 34
        implicitHeight: 34
        hoverEnabled: true
        Accessible.name: hint
        ToolTip.visible: hovered
        ToolTip.delay: 450
        ToolTip.text: hint
        background: Rectangle { radius: 7; color: icon.hovered ? Qt.tint(icon.fill, Qt.alpha(root.ink,.09)) : icon.fill }
        contentItem: Canvas {
            property color stroke: icon.tint
            property string shape: icon.glyph
            onStrokeChanged: requestPaint()
            onShapeChanged: requestPaint()
            onPaint: {
                const c = getContext("2d")
                c.reset()
                c.translate((width-24)/2,(height-24)/2)
                c.lineWidth = 1.7
                c.lineJoin = c.lineCap = "round"
                c.strokeStyle = c.fillStyle = stroke
                function line(points) {
                    c.beginPath()
                    c.moveTo(points[0],points[1])
                    for (let i=2;i<points.length;i+=2) c.lineTo(points[i],points[i+1])
                    c.stroke()
                }
                function box(x,y,w,h,r) { c.beginPath(); c.roundedRect(x,y,w,h,r,r); c.stroke() }
                switch(shape) {
                case "back": line([10,6,4,12,10,18]); line([4,12,20,12]); break
                case "history": box(3,4,18,16,4); line([9,4,9,20]); break
                case "new": line([13,4,7,4,4,5,3,8,3,17,4,20,7,21,16,21,19,20,20,17,20,12]); line([10,11,18,3,21,6,13,14,9,15,10,11]); break
                case "screen": box(2,4,20,13,2); line([12,17,12,21]); line([7,21,17,21]); break
                case "plus": line([4,12,20,12]); line([12,4,12,20]); break
                case "send": line([12,20,12,4]); line([5,11,12,4,19,11]); break
                case "stop": c.fillRect(7,7,10,10); break
                case "copy": box(8,8,12,13,3); line([5,16,4,15,4,5,6,3,14,3,16,5]); break
                case "delete": line([4,6,20,6]); line([9,6,9,3,15,3,15,6]); line([6,6,7,20,17,20,18,6]); break
                default: line([7,7,17,17]); line([17,7,7,17])
                }
            }
        }
    }
    component WinkingSmile: Canvas {
        id: smile
        property real wink: 0
        property color ink: theme.foreground
        onInkChanged: requestPaint()
        onWinkChanged: requestPaint()
        onVisibleChanged: if (visible) { wink = 0; requestPaint() }
        SequentialAnimation on wink {
            running: smile.visible
            loops: Animation.Infinite
            PauseAnimation { duration: 1300 }
            NumberAnimation { to: 1; duration: 130; easing.type: Easing.InOutQuad }
            PauseAnimation { duration: 170 }
            NumberAnimation { to: 0; duration: 140; easing.type: Easing.InOutQuad }
            PauseAnimation { duration: 260 }
        }
        onPaint: {
            const c = getContext("2d")
            c.reset()
            c.scale(width/100, height/100)
            c.strokeStyle = ink
            c.lineWidth = 7
            c.lineCap = "round"
            c.beginPath()
            c.moveTo(26, 22)
            c.lineTo(26, 38)
            c.moveTo(74 - 9*wink, 22 + 10*wink)
            c.lineTo(74 + 9*wink, 38 - 8*wink)
            c.moveTo(10, 56)
            c.bezierCurveTo(26, 88, 74, 88, 90, 56)
            c.stroke()
        }
    }
    WinkingSmile {
        objectName: "emptySmile"
        visible: root.empty && !backend.thinking
        width: 94; height: 94
        anchors.horizontalCenter: parent.horizontalCenter
        y: header.height + (parent.height-header.height-height)/2
    }
    RowLayout {
        id: header
        WindowDrag {}
        HoverHandler { cursorShape: Qt.OpenHandCursor }
        width: parent.width
        spacing: 6
        Label {
            objectName: "greeting"
            visible: root.empty && !status.visible
            text: qsTr("Enter to ask your agent")
            color: theme.accent
        }
        Canvas {
            id: wave
            objectName: "thinkingWave"
            visible: backend.thinking
            Layout.preferredWidth: Math.min(90, root.width * .14)
            Layout.preferredHeight: 30
            property real phase: 0
            NumberAnimation on phase {
                running: wave.visible
                from: 0; to: 2*Math.PI
                duration: 1500
                loops: Animation.Infinite
            }
            onPhaseChanged: requestPaint()
            onPaint: {
                const c = getContext("2d")
                c.reset()
                c.lineWidth = 1.8
                for (let i = 0; i < 3; ++i) {
                    c.strokeStyle = i === 0 ? root.ink : Qt.alpha(theme.accent, i === 1 ? .95 : .55)
                    c.beginPath()
                    c.moveTo(6, 15)
                    for (let x = 6; x <= width-2; ++x) {
                        const t = (x-6)/(width-8)
                        const amplitude = (11-2*i)*Math.sin(Math.PI*t)
                        c.lineTo(x, 15 + amplitude*Math.sin(4*Math.PI*t-phase+i*2*Math.PI/3))
                    }
                    c.stroke()
                }
                c.fillStyle = Qt.alpha(theme.accent, .32)
                c.beginPath()
                c.arc(6, 15, 5 + Math.sin(phase), 0, 2*Math.PI)
                c.fill()
                c.fillStyle = root.ink
                c.beginPath()
                c.arc(6, 15, 2, 0, 2*Math.PI)
                c.fill()
            }
        }
        Label {
            id: status
            objectName: "chatStatus"
            visible: text.length > 0
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: theme.accent
            text: root.notice || (backend.thinking ? qsTr("Codex is thinking…") :
                backend.chatFailed ? qsTr("No reply. Check Codex and try again.") :
                !root.empty ? qsTr("Enter to ask a follow-up") : "")
        }
        Item {
            Layout.fillWidth: !status.visible
            Layout.fillHeight: true
        }
        IconButton { glyph: "history"; objectName: "historyButton"; hint: qsTr("Chat history"); onClicked: drawer.open() }
        Button {
            visible: !backend.thinking
            objectName: "newChat"
            HandCursor {}
            text: qsTr("New chat")
            onClicked: { backend.clearChat(); root.enter("") }
        }
        WinkingSmile {
            objectName: "thinkingSmile"
            visible: backend.thinking
            Layout.preferredWidth: 34
            Layout.preferredHeight: 34
        }
    }
    ListView {
        id: chat
        SmoothWheel { view: chat }
        visible: !root.empty
        anchors.top: header.bottom
        anchors.topMargin: 8
        anchors.bottom: parent.bottom
        width: parent.width
        clip: true
        spacing: 12
        model: backend.messages
        ScrollBar.vertical: ScrollBar { width: 6 }
        delegate: Item {
            required property string modelData
            required property int index
            readonly property int replyIndex: index
            readonly property bool mine: index % 2 === 0
            width: chat.width - 10
            height: downloads.y + downloads.height + (mine ? 0 : 38)
            Rectangle {
                id: bubble
                radius: 10
                width: Math.min(parent.width * .91, message.implicitWidth + 32)
                x: mine ? parent.width - width : 0
                height: message.contentHeight + 24
                color: Qt.alpha(mine ? theme.accent : theme.foreground, mine ? .18 : .07)
                border.color: Qt.alpha(mine ? theme.accent : theme.foreground, .16)
                TextEdit {
                    id: message
                    x: 16; y: 12
                    width: parent.width - 2*x
                    readOnly: true
                    selectByMouse: true
                    objectName: mine ? "" : "assistantReply"
                    readonly property string firstLine: modelData.split("\n", 1)[0]
                    readonly property bool equation: !mine && firstLine.length <= 140
                        && /[=≈]/.test(firstLine) && /[0-9]/.test(firstLine)
                    textFormat: equation ? TextEdit.RichText : TextEdit.PlainText
                    function escapeText(value) {
                        return value.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
                    }
                    wrapMode: TextEdit.Wrap
                    font.pixelSize: 16
                    color: root.ink
                    text: equation
                        ? "<b>" + escapeText(firstLine) + "</b>"
                          + escapeText(modelData.slice(firstLine.length)).replace(/\n/g, "<br>")
                        : modelData
                }
            }
            IconButton {
                visible: !mine
                y: downloads.y + downloads.height + 4
                glyph: "copy"; hint: qsTr("Copy response"); tint: root.muted
                onClicked: { backend.copyReply(modelData); root.tell(qsTr("Copied")) }
            }
            Column {
                id: downloads
                y: bubble.height + 8
                width: parent.width
                spacing: 6
                Repeater {
                    model: backend.attachments[replyIndex] || []
                    delegate: Rectangle {
                        id: card
                        required property var modelData
                        required property int index
                        width: preview.visible ? Math.min(downloads.width, 550) : downloads.width
                        height: details.height + 20
                        radius: 10
                        color: Qt.alpha(root.ink, .055)
                        border.color: Qt.alpha(save.hovered || launch.hovered || view.hovered ? theme.accent : root.ink,
                                               save.hovered || launch.hovered || view.hovered ? .55 : .16)
                        RowLayout {
                            id: details
                            x: 10; y: 10
                            width: parent.width - 20
                            spacing: 8
                            Image {
                                id: preview
                                objectName: visible ? "attachmentPreview" : ""
                                visible: source.toString() !== "" && status !== Image.Error
                                Layout.preferredWidth: card.width < 400 ? 42 : 68
                                Layout.preferredHeight: 48
                                source: card.modelData.image
                                sourceSize: Qt.size(160, 120)
                                asynchronous: true
                                fillMode: Image.PreserveAspectFit
                                TapHandler { onTapped: view.click() }
                                HandCursor {}
                            }
                            Rectangle {
                                visible: !preview.visible
                                Layout.preferredWidth: 46
                                Layout.preferredHeight: 40
                                radius: 7
                                color: Qt.alpha(theme.accent, .14)
                                Label {
                                    anchors.centerIn: parent
                                    text: card.modelData.type || "—"
                                    textFormat: Text.PlainText
                                    font.pixelSize: 11
                                    font.bold: true
                                    color: theme.accent
                                }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                spacing: 2
                                Label {
                                    Layout.fillWidth: true
                                    text: save.saved ? save.saved.split("/").pop() : card.modelData.name
                                    textFormat: Text.PlainText
                                    elide: Text.ElideMiddle
                                    font.weight: Font.DemiBold
                                    color: root.ink
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: card.modelData.size + (save.saved ? "  ·  " + save.saved.slice(0, save.saved.lastIndexOf("/")) : "")
                                    textFormat: Text.PlainText
                                    elide: Text.ElideLeft
                                    color: root.muted
                                    font.pixelSize: 12
                                }
                            }
                            AbstractButton {
                                id: view
                                objectName: visible ? "previewButton" : ""
                                HandCursor {}
                                visible: preview.visible
                                text: qsTr("Preview")
                                padding: 9
                                hoverEnabled: true
                                background: Rectangle {
                                    radius: 7
                                    color: Qt.alpha(theme.accent, view.down ? .24 : view.hovered ? .16 : .07)
                                    border.color: Qt.alpha(theme.accent, .45)
                                }
                                contentItem: Label {
                                    text: view.text
                                    color: theme.accent
                                    font.weight: Font.DemiBold
                                }
                                onClicked: {
                                    imageTitle.text = card.modelData.name
                                    fullImage.source = preview.source
                                    viewer.open()
                                }
                            }
                            Button {
                                id: launch
                                objectName: "openButton"
                                property bool failed: false
                                text: failed ? qsTr("Retry open") : qsTr("Open")
                                flat: true
                                Material.foreground: theme.accent
                                HandCursor {}
                                onClicked: {
                                    if (!save.saved) save.click()
                                    failed = !!save.saved && !backend.openDownload(save.saved)
                                    editor.forceActiveFocus()
                                }
                            }
                            AbstractButton {
                                id: save
                                objectName: "downloadButton"
                                HandCursor {}
                                property string saved: ""
                                property bool attempted: false
                                enabled: !saved
                                hoverEnabled: true
                                padding: 10
                                text: saved ? qsTr("Saved") : attempted ? qsTr("Retry download") : qsTr("Download")
                                background: Rectangle {
                                    radius: 7
                                    color: save.saved ? Qt.alpha(theme.accent, .12) : theme.accent
                                    opacity: save.down ? .7 : save.hovered ? .9 : 1
                                }
                                contentItem: Label {
                                    text: (save.saved ? "✓  " : "↓  ") + save.text
                                    font.weight: Font.DemiBold
                                    color: save.saved ? theme.accent : theme.accentForeground
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                onClicked: {
                                    saved = backend.download(replyIndex, card.index)
                                    attempted = true
                                    editor.forceActiveFocus()
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    Rectangle {
        id: composer
        WindowDrag { objectName: "composerDrag" }
        Item {
            anchors.fill: parent
            HoverHandler { cursorShape: Qt.OpenHandCursor }
        }
        radius: 10
        parent: root.bar
        width: parent.width
        height: Math.max(64, input.height + 24) + (chips.visible ? 42 : 0)
        color: "transparent"
        border.color: drop.containsDrag ? theme.accent : Qt.alpha(root.ink, editor.activeFocus ? .42 : .22)
        IconButton {
            x: 9; y: parent.height-49
            glyph: "back"; hint: qsTr("Back to search"); onClicked: root.back()
        }
        ListView {
            id: chips
            x: 16; y: 10; width: parent.width-32; height: 36
            visible: count > 0
            clip: true
            orientation: ListView.Horizontal
            spacing: 6
            model: backend.uploads
            onCountChanged: positionViewAtEnd()
            delegate: Rectangle {
                required property int index
                required property string modelData
                readonly property url shot: backend.screenshot(index)
                readonly property bool captured: shot.toString() !== ""
                width: Math.min(230, fileName.implicitWidth + (captured ? 92 : 48)); height: 36
                Image {
                    x: 5; y: 4; width: 38; height: 28
                    source: parent.shot
                    sourceSize: Qt.size(100, 70)
                    fillMode: Image.PreserveAspectFit
                    cache: false
                }
                MouseArea {
                    width: parent.width-36; height: parent.height
                    enabled: parent.captured
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        imageTitle.text = modelData
                        fullImage.source = parent.shot
                        viewer.open()
                    }
                }
                radius: 7; color: Qt.alpha(root.ink,.085)
                Label {
                    id: fileName
                    anchors.verticalCenter: parent.verticalCenter
                    x: parent.captured ? 49 : 10; width: parent.width-x-34
                    color: root.ink; text: modelData; textFormat: Text.PlainText; elide: Text.ElideMiddle
                }
                IconButton { anchors.right: parent.right; glyph: "close"; hint: qsTr("Remove file"); onClicked: backend.detach(index) }
            }
        }
        ScrollView {
            id: input
            SmoothWheel { view: input.contentItem }
            x: 50; y: (parent.height-height + (chips.visible ? 42 : 0))/2
            width: parent.width-184
            height: Math.min(126, Math.max(27,editor.contentHeight+4))
            clip: true
            contentWidth: availableWidth
            TextArea {
                id: editor
                HoverHandler { cursorShape: Qt.OpenHandCursor }
                selectByMouse: false
                objectName: "composer"
                leftPadding: 0
                rightPadding: 0
                topPadding: 0
                bottomPadding: 0
                background: null
                font.pixelSize: root.Window.window.scaled(20)
                wrapMode: TextEdit.Wrap
                color: root.ink
                placeholderTextColor: root.muted
                Label {
                    visible: !editor.text.length && !editor.preeditText.length
                    text: qsTr("Ask anything")
                    font: editor.font
                    color: root.muted
                }
                Keys.priority: Keys.BeforeItem
                Keys.onPressed: event => {
                    if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && !(event.modifiers & Qt.ShiftModifier)) {
                        event.accepted = true
                        root.send()
                    } else if (event.key === Qt.Key_Backspace && !text.length && !backend.uploads.length) {
                        event.accepted = true
                        root.back()
                    }
                }
            }
        }
        IconButton {
            objectName: "screenButton"
            x: parent.width-124; y: parent.height-49
            glyph: "screen"; hint: qsTr("Capture screen")
            onClicked: captureMenu.open()
            Menu {
                id: captureMenu
                width: Math.max(180, regionOption.implicitWidth, fullOption.implicitWidth) + leftPadding + rightPadding
                y: parent.height
                x: parent.width - width
                background: Rectangle { radius: 8; color: theme.background; border.color: root.soft }
                MenuItem {
                    id: regionOption
                    objectName: "captureRegion"
                    HandCursor {}
                    text: qsTr("Select region")
                    onTriggered: root.capture(true)
                }
                MenuItem {
                    id: fullOption
                    objectName: "captureFull"
                    HandCursor {}
                    text: qsTr("Entire screen")
                    onTriggered: root.capture(false)
                }
            }
        }
        IconButton {
            objectName: "attachButton"
            x: parent.width-84; y: parent.height-49
            glyph: "plus"; hint: qsTr("Add files")
            onClicked: picker.open()
        }
        IconButton {
            objectName: "sendButton"
            x: parent.width-44; y: parent.height-49
            glyph: backend.thinking ? "stop" : "send"
            hint: backend.thinking ? qsTr("Stop generating") : qsTr("Send message")
            enabled: backend.thinking || editor.text.trim().length > 0
            tint: enabled ? theme.accent : root.muted
            onClicked: {
                if (backend.thinking) { const last = backend.messages[backend.messages.length-1]; backend.stop(); root.enter(last) }
                else root.send()
            }
        }
    }
    Dialogs.FileDialog {
        id: picker
        fileMode: Dialogs.FileDialog.OpenFiles
        onAccepted: root.add(selectedFiles)
    }
    DropArea {
        id: drop
        parent: root.Window.window.contentItem
        enabled: root.visible
        anchors.fill: parent
        onDropped: event => { if (event.hasUrls) { root.add(event.urls); event.acceptProposedAction() } }
    }
    Drawer {
        id: drawer
        objectName: "historyDrawer"
        interactive: root.visible
        Overlay.modal: Rectangle { color: "#66000000" }
        width: Math.min(310, root.width * .85)
        height: root.Window.window.height
        background: Rectangle { color: theme.background }
        onOpened: filter.forceActiveFocus()
        onClosed: { filter.clear(); if (root.visible) editor.forceActiveFocus() }
        ColumnLayout {
            Shortcut {
                sequence: "Ctrl+H"
                enabled: drawer.visible && !confirm.visible
                onActivated: drawer.close()
            }
            anchors.fill: parent; anchors.margins: 14
            spacing: 10
            RowLayout {
                Label { text: qsTr("Chat history"); color: root.ink; font.pixelSize: 18; font.bold: true; Layout.fillWidth: true }
                IconButton { glyph: "close"; hint: qsTr("Close"); onClicked: drawer.close() }
            }
            TextField {
                id: filter
                objectName: "historyFilter"
                Layout.fillWidth: true
                color: root.ink; placeholderTextColor: root.muted
                placeholderText: qsTr("Search chats")
                background: Rectangle { radius: 7; color: root.soft }
            }
            ListView {
                id: results
                SmoothWheel { view: results }
                Layout.fillWidth: true; Layout.fillHeight: true
                clip: true
                model: backend.history.filter(c => c.turns.join(" ").toLowerCase().includes(filter.text.toLowerCase()))
                Label { visible: !results.count; text: qsTr("No chats found"); color: root.muted }
                delegate: Rectangle {
                    required property var modelData
                    width: results.width; height: 44; radius: 7
                    color: backend.chatId === modelData.id || open.hovered ? root.soft : "transparent"
                    AbstractButton {
                        id: open
                        objectName: "openChat"
                        HandCursor {}
                        width: parent.width-40; height: parent.height
                        leftPadding: 10; hoverEnabled: true
                        contentItem: Label {
                            text: modelData.turns[0].replace(/\s+/g," ")
                            textFormat: Text.PlainText; color: root.ink; elide: Text.ElideRight
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: {
                            if (backend.thinking) { drawer.close(); root.tell(qsTr("Stop generating first")); return }
                            backend.openChat(modelData.id)
                            drawer.close()
                            root.enter("")
                        }
                    }
                    IconButton {
                        anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                        glyph: "delete"; hint: qsTr("Delete chat"); tint: root.muted
                        onClicked: { confirm.chatKey = modelData.id; confirm.open() }
                    }
                }
            }
            Label { text: qsTr("History saves text only."); color: root.muted }
        }
        Dialog {
            id: confirm
            property string chatKey
            anchors.centerIn: parent
            modal: true
            title: qsTr("Delete this chat?")
            standardButtons: Dialog.Yes | Dialog.No
            HandCursor { parent: confirm.visible ? confirm.standardButton(Dialog.Yes) : null }
            HandCursor { parent: confirm.visible ? confirm.standardButton(Dialog.No) : null }
            onAccepted: if (!backend.deleteChat(chatKey)) { drawer.close(); root.tell(qsTr("Could not delete chat")) }
        }
    }
}
