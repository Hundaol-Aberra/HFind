import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    function scaled(px: int): int { return Math.round(px * theme.textSize / 12) }
    font.pixelSize: scaled(13)
    width: 700
    property string toolMode: ""
    readonly property bool inTool: toolMode !== ""
    readonly property bool autoCalc: backend.mode === "calc" && backend.rows.length > 0 && !inTool
    readonly property bool expanded: autoCalc || inTool || chatting
        || (backend.mode === "go" && backend.status === "error" && field.text.trim().length > 0)
    readonly property int targetHeight: expanded ? (backend.mode === "ai" ? 560 : (backend.mode === "file" || backend.mode === "dict") ? 470 : 360)
                                       : help.visible ? Math.max(320, scaled(260)) : 64
    height: targetHeight

    component ModeIcon: Canvas {
        id: symbol
        required property bool calculator
        required property color ink
        property bool book: false
        property bool animated: false
        property real phase: 0
        onInkChanged: requestPaint()
        onBookChanged: requestPaint()
        onCalculatorChanged: requestPaint()
        onPhaseChanged: requestPaint()
        onVisibleChanged: if (visible) requestPaint()
        NumberAnimation on phase {
            running: symbol.animated && symbol.visible
            from: 0; to: 4
            duration: 3200
            loops: Animation.Infinite
        }
        onPaint: {
            const c = getContext("2d")
            c.reset()
            c.scale(width / 24, height / 24)
            c.strokeStyle = c.fillStyle = ink
            c.lineWidth = width > 30 ? .85 : 1.6
            c.lineCap = c.lineJoin = "round"
            function line(x, y, u, v) {
                c.beginPath()
                c.moveTo(x, y)
                c.lineTo(u, v)
                c.stroke()
            }
            if (book) {
                for (const edge of [2, 22]) {
                    c.beginPath()
                    c.moveTo(12, 6)
                    c.quadraticCurveTo((edge + 12)/2, 2.5, edge, 4)
                    c.lineTo(edge, 19)
                    c.quadraticCurveTo((edge + 12)/2, 17.5, 12, 21)
                    c.closePath()
                    c.stroke()
                }
                return
            }
            if (!calculator) {
                c.beginPath()
                c.moveTo(13, 2)
                c.lineTo(5, 2)
                c.lineTo(5, 22)
                c.lineTo(19, 22)
                c.lineTo(19, 8)
                c.closePath()
                c.stroke()
                line(13, 2, 13, 8)
                line(13, 8, 19, 8)
                line(9, 12, 15, 12)
                line(9, 16, 13, 16)
                return
            }
            function box(x, y, w, h, r, filled) {
                c.beginPath()
                c.roundedRect(x, y, w, h, r, r)
                if (filled) c.fill()
                else c.stroke()
            }
            const compact = width <= 30
            box(3.5, 1.5, 17, 21, 2, false)
            if (compact) {
                box(6.5, 4.5, 11, 4, .6, false)
                for (let i = 0; i < 9; ++i) {
                    const press = Math.max(0, 1 - Math.abs(phase - .3 - i*.32)*4)
                    const size = 2.2 + .8*press
                    box(7.5 + i%3*4.5 - size/2, 12 + Math.floor(i/3)*3.6 - size/2, size, size, .45, true)
                }
                return
            }

            // Keep the wink inside the display, separate from the keys.
            c.lineWidth = .55
            box(5.4, 3.5, 13.2, 5.6, .7, false)
            const wink = Math.max(0, 1 - Math.abs(phase - 2.9) * 4)
            c.lineWidth = .65
            line(9.9, 4.9, 9.9, 5.8)
            line(14.1-.55*wink, 4.9+.5*wink, 14.1+.55*wink, 5.8-.4*wink)
            c.beginPath()
            c.moveTo(10.4, 6.9)
            c.quadraticCurveTo(12, 8.5, 13.6, 6.9)
            c.stroke()

            const sequence = [3, 7, 2, 8, 0, 5, 1, 6, 4]
            for (let i = 0; i < 9; ++i) {
                const press = Math.max(0, 1 - Math.abs(phase - .25 - sequence[i]*.25)*4)
                const size = 2.35 + .5*press
                c.fillStyle = Qt.tint(ink, Qt.alpha(theme.accent, press))
                box(6.6 + i%3*3.5 - size/2, 11.95 + Math.floor(i/3)*3.65 - size/2, size, size, .55, true)
            }
            c.lineWidth = .52
            line(16, 11.95, 18.2, 11.95)
            line(17.1, 10.85, 17.1, 13.05)
            line(16, 15.6, 18.2, 15.6)
            c.fillStyle = theme.accent
            box(15.5, 17.65, 3.2, 3.2, .65, true)
            c.strokeStyle = theme.accentForeground
            c.lineWidth = .36
            line(16.3, 18.85, 17.9, 18.85)
            line(16.3, 19.65, 17.9, 19.65)
        }
    }

    component WindowDrag: DragHandler {
        target: null
        acceptedButtons: Qt.LeftButton
        onActiveChanged: if (active) win.startSystemMove()
    }

    component SmoothList: ListView {
        id: resultList
        pixelAligned: false
        flickDeceleration: 1800
        maximumFlickVelocity: 3200
        boundsBehavior: Flickable.StopAtBounds
        highlightMoveDuration: 160
        highlightMoveVelocity: -1

        ScrollBar.vertical: ScrollBar {
            id: rail
            objectName: "scrollRail"
            width: 10
            padding: 0
            leftPadding: 6
            rightPadding: 2
            background: null
            contentItem: Rectangle {
                objectName: "scrollThumb"
                color: Qt.alpha(theme.foreground, .45)
                opacity: rail.size < 1 ? (rail.active || rail.hovered || wheel.active ? 1 : .55) : 0
                Behavior on opacity { NumberAnimation { duration: 150 } }
            }
        }

        SmoothWheel { id: wheel; view: resultList }
    }

    property string restoredResult: ""
    readonly property bool chatting: backend.mode === "ai" && /^\s*hai\s/i.test(field.text)
    // Keep the command outside the editable text in file, calculator and dictionary modes.
    function setQuery(input, detectMath = true) {
        const command = /^\s*h(file|calc|dict)\s+/i.exec(input)
        toolMode = command ? command[1].toLowerCase() : ""
        field.text = command ? input.slice(command[0].length) : input
        field.cursorPosition = field.length
        backend.search(input, detectMath)
        if (!chatting) field.forceActiveFocus()
    }
    function leaveTool() {
        backend.flushRecent()
        restoredResult = ""
        setQuery("")
    }
    function leaveChat() {
        while (backend.uploads.length) backend.detach(0)
        field.text = ""
        backend.search("")
        field.forceActiveFocus()
    }
    minimumWidth: 390
    // Keep Wayland size constraints in sync when the result panel opens or closes.
    minimumHeight: targetHeight
    maximumHeight: targetHeight
    visible: true
    // Hyprland disables full-window blur while the edges are transparent.
    title: reveal.phase < 0.86 ? "HFind — Transition" : "HFind"
    color: "transparent"

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft

    readonly property color highlight: theme.accent
    readonly property color emphasis: Qt.tint(theme.foreground, Qt.alpha(theme.accent, .32))

    Shortcut { sequence: "Ctrl+Q"; onActivated: win.close() }
    Shortcut { sequence: "Ctrl+W"; onActivated: win.close() }
    Shortcut { sequence: "Esc"; enabled: !help.visible && !panel.previewOpen && !recents.opened; onActivated: win.close() }
    Shortcut { sequence: "F1"; onActivated: help.visible ? help.close() : help.open() }
    Shortcut { sequence: "Ctrl+?"; onActivated: help.visible ? help.close() : help.open() }
    Shortcut { sequence: "Ctrl+L"; onActivated: { if (chatting) panel.selectQuery(); else { field.forceActiveFocus(); field.selectAll() } } }
    Shortcut { sequence: "Ctrl+H"; enabled: recents.visible && !recents.opened; onActivated: recents.showHistory() }
    Shortcut { sequence: "Ctrl+Return"; enabled: !win.chatting && !recents.opened; onActivated: backend.activate(list.currentIndex, true) }

    property bool closingNow: false
    onClosing: event => {
        if (!visible || reveal.phase <= 0) return
        event.accepted = false
        if (closingNow) return
        closingNow = true
        opening.stop()
        closingMotion.start()
    }

    Item {
        id: reveal
        objectName: "elasticReveal"
        anchors.centerIn: parent
        height: parent.height
        // Reverse the same curve, even if dismissed partway through opening.
        property real phase: 0
        readonly property real progress: {
            if (phase < 0.63) return (1 - Math.cos(Math.PI * phase / 0.63)) / 2
            if (phase >= 0.86) return 1
            const bounce = Math.sin(Math.PI * (phase - 0.63) / 0.23)
            return 1 - 0.028 * bounce * bounce
        }
        // Keep text on whole pixels and both edges equally far from center.
        width: Math.max(0, parent.width - 2 * Math.round(parent.width * (1 - progress) / 2))
        clip: phase < 1
        opacity: Math.min(1, phase * 5)
        NumberAnimation on phase {
            id: opening
            from: 0
            to: 1
            duration: 215
        }
        NumberAnimation {
            id: closingMotion
            target: reveal
            property: "phase"
            to: 0
            duration: Math.round(185 * reveal.phase)
            onFinished: win.close()
        }
    }

    Rectangle {
        parent: reveal
        anchors.centerIn: parent
        width: win.width
        height: win.height
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true
        radius: (win.chatting || win.inTool) ? 10 : 0
        // Leave the backdrop translucent for Hyprland's compositor blur.
        color: Qt.alpha(theme.background, .66 + .28 * Math.min(1, (1 - reveal.phase) / .14))
        border.width: win.expanded ? 1 : 0
        border.color: Qt.alpha(theme.foreground, .24)
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: win.expanded ? 20 : 0
            anchors.topMargin: 0
            spacing: 14
            Rectangle {
                Layout.fillWidth: true
                objectName: "searchBar"
                radius: win.inTool ? 10 : 0
                visible: !win.chatting
                Layout.leftMargin: win.expanded ? -20 : 0
                Layout.rightMargin: win.expanded ? -20 : 0
                implicitHeight: 64
                color: "transparent"
                border.color: Qt.alpha(theme.foreground, field.activeFocus ? .42 : .22)
                // Keep the drag surface behind the editor and the help button.
                Item {
                    anchors.fill: parent
                    WindowDrag { objectName: "barDrag" }
                    HoverHandler { cursorShape: Qt.OpenHandCursor }
                }
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: win.inTool ? 9 : 22
                    anchors.rightMargin: 14
                    spacing: win.inTool ? 9 : 16
                    ToolButton {
                        objectName: "toolBack"
                        visible: win.inTool
                        implicitWidth: 34
                        implicitHeight: 34
                        Accessible.name: qsTr("Back to search")
                        ToolTip.text: Accessible.name
                        ToolTip.visible: hovered
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        contentItem: Label {
                            text: "←"
                            font.pixelSize: win.scaled(23)
                            color: theme.foreground
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: win.leaveTool()
                    }
                    Rectangle {
                        visible: !win.inTool
                        opacity: theme.light ? 1 : .72
                        implicitWidth: 18; implicitHeight: 18; radius: 9; antialiasing: true
                        color: "transparent"; border.width: 2; border.color: theme.foreground
                        Rectangle { x: 13; y: 17; width: 10; height: 2; radius: 1; rotation: 45; antialiasing: true; color: theme.foreground }
                    }
                    TextInput {
                        id: field
                        objectName: "query"
                        Layout.fillWidth: true
                        focus: true
                        clip: true
                        font.pixelSize: win.scaled(20)
                        color: theme.foreground
                        selectionColor: theme.accent
                        selectedTextColor: theme.accentForeground
                        selectByMouse: false
                        WindowDrag { objectName: "queryDrag" }
                        text: initialQuery
                        Component.onCompleted: win.setQuery(initialQuery)
                        onTextEdited: {
                            win.restoredResult = ""
                            if (/^\s*h(file|calc|dict)\s/i.test(text) || (win.inTool && /^\s*hai\s/i.test(text)))
                                win.setQuery(text)
                            else backend.search(win.inTool ? "h" + win.toolMode + " " + text : text)
                        }
                        onAccepted: {
                            if (!win.inTool && !win.autoCalc && /^(ai|file|dict|calc)$/.test(backend.mode))
                                win.setQuery("h" + backend.mode + " ")
                            else backend.activate(backend.mode === "go" ? 0 : list.currentIndex)
                        }
                        Keys.onBackPressed: event => {
                            event.accepted = win.inTool
                            if (event.accepted) win.leaveTool()
                        }
                        Keys.onPressed: event => {
                            if (win.inTool && event.key === Qt.Key_Backspace && !text.length && !inputMethodComposing) {
                                event.accepted = true
                                win.leaveTool()
                            }
                        }
                        Keys.onDownPressed: list.incrementCurrentIndex()
                        Keys.onUpPressed: list.decrementCurrentIndex()
                        Label {
                            visible: !field.text && !field.preeditText
                            text: win.toolMode === "file" ? qsTr("Type a file name")
                                : win.toolMode === "calc" ? qsTr("Enter a calculation")
                                : win.toolMode === "dict" ? qsTr("Type an English word")
                                : qsTr("Search Google or type hfile, hai, hcalc, hdict")
                            opacity: .65
                            font: field.font
                            width: parent.width
                            elide: Text.ElideRight
                        }
                    }
                    SectionHistory {
                        id: recents
                        visible: win.inTool
                        onDismissed: field.forceActiveFocus()
                        onRestore: (query, result) => {
                            win.restoredResult = result
                            win.setQuery("h" + backend.mode + " " + query)
                            list.restoreSelection()
                        }
                    }
                    ToolButton {
                        objectName: "helpButton"
                        visible: win.expanded
                        background: Rectangle {
                            implicitWidth: 38; implicitHeight: 28
                            color: Qt.alpha(theme.foreground, .08)
                            border.color: Qt.alpha(theme.foreground, .20)
                        }
                        text: "F1"; onClicked: help.open(); focusPolicy: Qt.NoFocus }
                }
            }
            Item {
                id: chatBar
                visible: win.chatting
                Layout.fillWidth: true
                Layout.leftMargin: -20
                Layout.rightMargin: -20
                implicitHeight: panel.barHeight
            }
            RowLayout {
                visible: win.expanded
                Layout.fillWidth: true
                spacing: 10
                Repeater {
                    model: ["go", "file", "ai", "calc", "dict"]
                    delegate: Rectangle {
                        required property string modelData
                        required property int index
                        Layout.fillWidth: true
                        implicitHeight: Math.max(36, win.scaled(27))
                        radius: (win.chatting || win.inTool) ? 7 : 0
                        readonly property bool selected: backend.mode === modelData
                        color: selected ? Qt.alpha(theme.accent, .94) : Qt.alpha(theme.foreground, tap.containsMouse ? .15 : .07)
                        border.color: Qt.alpha(theme.foreground, selected ? .42 : .16)
                        Row {
                            anchors.centerIn: parent
                            spacing: 6
                            ModeIcon {
                                objectName: modelData + "ModeIcon"
                                visible: win.width >= 510 && (book || calculator || modelData === "file")
                                book: modelData === "dict"
                                calculator: modelData === "calc"
                                animated: calculator && (tap.containsMouse || backend.mode === "calc")
                                ink: modeLabel.color
                                width: Math.min(28, win.scaled(24)); height: width
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            Label {
                                id: modeLabel
                                text: [win.width >= 510 ? "↗   Google" : "Google", "hfile", "✧   hai", "hcalc", "hdict"][index]
                                font.weight: Font.Medium
                                font.pixelSize: Math.min(win.scaled(15), Math.floor(parent.parent.width / 4.6))
                                color: parent.parent.selected ? theme.accentForeground : theme.foreground
                                anchors.verticalCenter: parent.verticalCenter
                            }
                        }
                        MouseArea {
                            id: tap
                            objectName: modelData + "Button"
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (win.chatting && selected) { panel.selectQuery(); return }
                                backend.flushRecent()
                                win.restoredResult = ""
                                const query = win.chatting ? panel.draft : win.inTool ? field.text : field.text.replace(/^\s*h(file|ai|calc|dict)(?:\s+|$)/i, "")
                                win.setQuery(modelData === "go" ? query : "h" + modelData + " " + query, modelData !== "go")
                            }
                        }
                    }
                }
            }
            Chat {
                id: panel
                bar: chatBar
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: win.chatting
                onBack: win.leaveChat()
                onVisibleChanged: if (visible) enter(field.text.replace(/^\s*hai\s+/i, ""))
            }
            Label {
                visible: win.expanded && backend.mode !== "ai"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                opacity: .75
                font.pixelSize: win.scaled(13)
                textFormat: Text.PlainText
                text: backend.status === "filesError" ? qsTr("Could not open this result.")
                    : backend.status === "error" && backend.mode === "go" ? qsTr("Could not launch your browser. Press Enter to retry.")
                    : backend.status === "error" ? qsTr("Action failed. Check fd or the default app.")
                    : backend.status === "invalid" ? qsTr("Check the expression")
                    : backend.status === "busy" ? qsTr("Searching…")
                    : backend.status === "none" ? qsTr("No matches")
                    : backend.status === "copied" ? qsTr("Copied")
                    : backend.mode === "dict" && backend.status === "undefined" ? qsTr("No definition found")
                    : backend.mode === "dict" && !backend.rows.length ? qsTr("English dictionary   ·   Try curious")
                    : backend.mode === "dict" ? backend.headword + "   ·   " + (backend.meanings[0]?.source || "WordNet") + "   ·   " + qsTr("Enter to copy definition")
                    : backend.mode === "calc" ? qsTr("Try 12 * (5 + 3)   ·   Enter to copy")
                    : backend.mode === "go" ? qsTr("Enter to search Google")
                    : backend.rows.length ? qsTr("Enter to open   ·   Ctrl+Enter for parent folder")
                    : qsTr("Type a file name")
            }
            SmoothList {
                id: list
                objectName: "fileList"
                visible: win.expanded && backend.mode !== "ai"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: backend.mode === "dict" ? 8 : backend.mode === "file" ? 3 : 0
                model: backend.rows
                ModeIcon {
                    objectName: "emptyModeIcon"
                    anchors.centerIn: parent
                    calculator: backend.mode === "calc"
                    animated: calculator
                    book: backend.mode === "dict"
                    visible: (book || calculator || backend.mode === "file") && !list.count && !backend.status
                    width: Math.min(list.height - 12, win.scaled(calculator ? 116 : 94))
                    height: width
                    ink: theme.foreground
                    opacity: calculator ? .95 : .7
                }
                function restoreSelection() {
                    if (!count) { currentIndex = -1; return }
                    const target = win.restoredResult ? backend.rows.indexOf(win.restoredResult) : -1
                    currentIndex = Math.max(0, target)
                }
                onModelChanged: restoreSelection()
                onCountChanged: restoreSelection()
                delegate: Rectangle {
                    required property string modelData
                    required property int index
                    id: result
                    readonly property bool definition: backend.mode === "dict"
                    readonly property bool fileResult: backend.mode === "file"
                    readonly property int slash: modelData.lastIndexOf("/")
                    width: list.width
                    radius: definition ? 9 : 0
                    height: definition ? entry.height + 24 : fileResult ? details.implicitHeight + 18 : backend.mode === "calc" ? Math.max(64, list.height) : Math.max(56, win.scaled(24) + 24)
                    color: Qt.alpha(win.highlight,ListView.isCurrentItem ? .19 : hover.containsMouse ? .12 : 0)
                    border.color: ListView.isCurrentItem ? Qt.alpha(win.highlight,.34) : "transparent"
                    Item {
                        id: shortcutHint
                        objectName: "fileShortcut"
                        visible: result.fileResult
                        LayoutMirroring.enabled: false
                        anchors.right: parent.right
                        anchors.rightMargin: 16
                        anchors.verticalCenter: parent.verticalCenter
                        width: keysLabel.implicitWidth
                        height: keysLabel.height + 2 + actionLabel.height * actionLabel.scale
                        opacity: .75
                        Label {
                            id: keysLabel
                            objectName: "shortcutKeys"
                            text: "CTRL + ENTER"
                            font.pixelSize: win.scaled(10)
                            font.weight: Font.Medium
                        }
                        Label {
                            id: actionLabel
                            objectName: "shortcutAction"
                            anchors.top: keysLabel.bottom
                            anchors.topMargin: 2
                            anchors.right: parent.right
                            text: qsTr("TO OPEN FOLDER")
                            font: keysLabel.font
                            transformOrigin: Item.TopRight
                            scale: Math.min(1, keysLabel.implicitWidth / Math.max(1, implicitWidth))
                        }
                    }
                    Column {
                        id: details
                        LayoutMirroring.enabled: false
                        visible: result.fileResult
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.right: shortcutHint.left
                        anchors.leftMargin: 16
                        anchors.rightMargin: 16
                        spacing: 3
                        Label {
                            objectName: "fileName"
                            width: parent.width
                            text: result.modelData.slice(result.slash + 1)
                            textFormat: Text.PlainText
                            maximumLineCount: 1
                            elide: Text.ElideMiddle
                            font.pixelSize: win.scaled(18)
                            font.weight: Font.DemiBold
                        }
                        Label {
                            objectName: "fileLocation"
                            width: parent.width
                            text: result.modelData.slice(0, result.slash) || "/"
                            textFormat: Text.PlainText
                            maximumLineCount: 1
                            elide: Text.ElideMiddle
                            font.pixelSize: win.scaled(14)
                            opacity: .75
                        }
                    }
                    Loader {
                        id: entry
                        z: 1
                        active: result.definition
                        x: 16; y: 12
                        width: parent.width - 32
                        sourceComponent: Column {
                            readonly property var sense: backend.meanings[result.index] || {}
                            readonly property var previous: backend.meanings[result.index - 1] || {}
                            spacing: 5
                            Label {
                                width: parent.width
                                wrapMode: Text.Wrap
                                textFormat: Text.PlainText
                                text: (result.index + 1) + "   " + (parent.sense.part || "")
                                    + (parent.sense.usage ? "   ·   " + parent.sense.usage : "")
                                color: theme.accent
                                font.weight: Font.DemiBold
                                font.pixelSize: win.scaled(13)
                            }
                            Label {
                                visible: !!parent.sense.ipa && parent.sense.ipa !== parent.previous.ipa
                                text: parent.sense.ipa || ""
                                textFormat: Text.PlainText
                                width: parent.width
                                wrapMode: Text.Wrap
                                font.pixelSize: win.scaled(15)
                                opacity: .85
                            }
                            Label {
                                objectName: "definition"
                                width: parent.width
                                text: result.modelData
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                font.pixelSize: win.scaled(17)
                            }
                            Label {
                                visible: !!parent.sense.example
                                width: parent.width
                                text: "“" + (parent.sense.example || "").replace(/\n/g, "”\n“") + "”"
                                font.italic: true
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                opacity: .8
                            }
                            Label {
                                visible: !!parent.sense.synonyms
                                width: parent.width
                                text: qsTr("Synonyms") + "  ·  " + (parent.sense.synonyms || "")
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                opacity: .8
                            }
                            Label {
                                visible: !!parent.sense.antonyms
                                width: parent.width
                                text: qsTr("Antonyms") + "  ·  " + (parent.sense.antonyms || "")
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                opacity: .8
                            }
                            AbstractButton {
                                id: originButton
                                focusPolicy: Qt.NoFocus
                                objectName: "originButton"
                                visible: !!parent.sense.origin && parent.sense.origin !== parent.previous.origin
                                checkable: true
                                padding: 3
                                text: qsTr("Word origin")
                                contentItem: Label {
                                    text: (originButton.checked ? "−  " : "+  ") + originButton.text
                                    color: theme.accent
                                    font.weight: Font.DemiBold
                                }
                            }
                            Label {
                                objectName: "wordOrigin"
                                visible: originButton.visible && originButton.checked
                                width: parent.width
                                text: parent.sense.origin || ""
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                lineHeight: 1.15
                            }
                        }
                    }
                    Label {
                        visible: !result.fileResult && !result.definition
                        anchors.fill: parent
                        anchors.margins: 12
                        horizontalAlignment: backend.mode === "calc" ? Text.AlignHCenter : Text.AlignLeft
                        fontSizeMode: Text.HorizontalFit
                        minimumPixelSize: win.scaled(14)
                        verticalAlignment: Text.AlignVCenter
                        font.pixelSize: win.scaled(backend.mode === "calc" ? 44 : 16)
                        textFormat: Text.PlainText
                        elide: Text.ElideMiddle
                        text: modelData
                    }
                    MouseArea { id: hover; anchors.fill: parent; hoverEnabled: true; onClicked: backend.activate(index) }
                }
            }
        }
    }
    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: parent
        modal: true
        focus: true
        width: Math.min(win.width - 32, Math.max(440, win.scaled(400)))
        background: Rectangle { color: theme.background; border.color: theme.accent }
        contentItem: Label {
            LayoutMirroring.enabled: win.rightToLeft
            wrapMode: Text.Wrap
            lineHeight: 1.45
            text: qsTr("hdict word  Look up an English word\n↑ ↓  Select\nEnter  Open, search or copy result\nCtrl+Enter  Open parent folder\nCtrl+L  Select query\nF1 / Ctrl+?  Help\nEsc  Dismiss\nCtrl+W / Ctrl+Q  Close")
        }
    }
}
