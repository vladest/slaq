import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Controls.Basic as Basic
import ".."

Basic.TextField {
    id: field
    implicitWidth: 260
    implicitHeight: 38
    readonly property int outlineTop: 7
    readonly property bool hasQuery: length > 0 || preeditText.length > 0
    property real floatProgress: hasQuery ? 1 : 0
    Behavior on floatProgress { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }

    // 0 = Current workspace, 1 = All workspaces, 2 = Current channel, 3 = Direct messages
    property int scope: 0
    property bool hasCurrentChannel: false
    property var historyModel: []
    property int highlightedHistoryIndex: -1

    signal scopeSelected(int scope)
    signal searchRequested(string query, int scope)
    signal removeHistoryItem(string query)
    signal clearHistoryRequested()

    readonly property var filteredHistory: {
        const items = historyModel || []
        const needle = field.text.trim().toLowerCase()
        if (!needle.length) {
            return items
        }
        const matches = []
        for (let i = 0; i < items.length; ++i) {
            if (items[i].toLowerCase().indexOf(needle) !== -1) {
                matches.push(items[i])
            }
        }
        return matches
    }

    function scopeShortLabel(sc) {
        switch (sc) {
        case 1: return qsTr("All")
        case 2: return qsTr("Channel")
        case 3: return qsTr("DMs")
        default: return qsTr("Workspace")
        }
    }

    function scopePlaceholder(sc) {
        switch (sc) {
        case 1: return qsTr("Search all workspaces…")
        case 2: return qsTr("Search current channel…")
        case 3: return qsTr("Search direct messages…")
        default: return qsTr("Search workspace…")
        }
    }

    function submitQuery(query) {
        const trimmed = (query || "").trim()
        if (!trimmed.length) {
            return
        }
        historyPopup.close()
        highlightedHistoryIndex = -1
        field.searchRequested(trimmed, field.scope)
    }

    placeholderText: scopePlaceholder(scope)
    leftPadding: 32
    rightPadding: rightControls.width + 8
    topPadding: outlineTop
    bottomPadding: 0
    verticalAlignment: TextInput.AlignVCenter
    selectByMouse: true
    font.pixelSize: 14
    placeholderTextColor: "transparent"
    Accessible.name: placeholderText

    onActiveFocusChanged: {
        if (activeFocus) {
            if (filteredHistory.length > 0) {
                historyPopup.open()
            }
        } else {
            historyPopup.close()
            highlightedHistoryIndex = -1
        }
    }

    onTextChanged: {
        highlightedHistoryIndex = -1
        if (activeFocus) {
            if (filteredHistory.length > 0) {
                if (!historyPopup.opened) {
                    historyPopup.open()
                }
            } else if (historyPopup.opened) {
                historyPopup.close()
            }
        }
    }

    onFilteredHistoryChanged: {
        if (highlightedHistoryIndex >= filteredHistory.length) {
            highlightedHistoryIndex = filteredHistory.length - 1
        }
        if (filteredHistory.length === 0 && historyPopup.opened) {
            historyPopup.close()
        }
    }

    Keys.onDownPressed: function(event) {
        if (filteredHistory.length === 0) {
            return
        }
        if (!historyPopup.opened) {
            historyPopup.open()
            highlightedHistoryIndex = 0
        } else {
            highlightedHistoryIndex = (highlightedHistoryIndex + 1) % filteredHistory.length
        }
        event.accepted = true
    }

    Keys.onUpPressed: function(event) {
        if (!historyPopup.opened || filteredHistory.length === 0) {
            return
        }
        if (highlightedHistoryIndex <= 0) {
            highlightedHistoryIndex = filteredHistory.length - 1
        } else {
            highlightedHistoryIndex -= 1
        }
        event.accepted = true
    }

    Keys.onReturnPressed: function(event) {
        if (historyPopup.opened && highlightedHistoryIndex >= 0 && highlightedHistoryIndex < filteredHistory.length) {
            field.text = filteredHistory[highlightedHistoryIndex]
        }
        submitQuery(field.text)
        event.accepted = true
    }

    Keys.onEnterPressed: function(event) {
        if (historyPopup.opened && highlightedHistoryIndex >= 0 && highlightedHistoryIndex < filteredHistory.length) {
            field.text = filteredHistory[highlightedHistoryIndex]
        }
        submitQuery(field.text)
        event.accepted = true
    }

    Keys.onEscapePressed: function(event) {
        if (historyPopup.opened) {
            historyPopup.close()
            highlightedHistoryIndex = -1
            event.accepted = true
            return
        }
        event.accepted = length > 0
        if (event.accepted) {
            clear()
        }
    }

    TapHandler {
        onTapped: {
            if (field.filteredHistory.length > 0 && !historyPopup.opened) {
                historyPopup.open()
            }
        }
    }

    background: Canvas {
        id: outline
        readonly property color stroke: field.activeFocus ? field.palette.highlight : Theme.divider(field.palette)
        readonly property real gapWidth: prompt.y <= field.outlineTop + 1 && prompt.text.length
                                         ? prompt.width + 6 : 0
        readonly property real gapX: prompt.x - 3
        onStrokeChanged: requestPaint()
        onGapWidthChanged: requestPaint()
        onGapXChanged: requestPaint()
        onPaint: {
            const p = getContext("2d")
            p.reset()
            p.strokeStyle = stroke
            p.lineWidth = 1
            p.beginPath()
            p.roundedRect(0.5, field.outlineTop + 0.5, width - 1, height - field.outlineTop - 1, 6, 6)
            p.stroke()
            if (gapWidth > 0) p.clearRect(gapX, field.outlineTop, gapWidth, 2)
        }
    }

    ToolButton {
        x: 2
        y: field.outlineTop
        width: 28
        height: field.height - y
        padding: 0
        focusPolicy: Qt.NoFocus
        Accessible.name: qsTr("Search")
        contentItem: Item {
            SidebarIcon {
                anchors.centerIn: parent
                width: 14
                height: 14
                symbol: "search"
                stroke: Theme.muted(field.palette)
            }
        }
        onClicked: {
            field.forceActiveFocus()
            if (field.text.trim().length) {
                field.submitQuery(field.text)
            }
        }
    }

    Text {
        id: prompt
        x: field.leftPadding + (12 - field.leftPadding) * field.floatProgress
        y: (field.outlineTop + (field.height - field.outlineTop) / 2) * (1 - field.floatProgress)
           + field.outlineTop * field.floatProgress - height / 2
        width: Math.min(implicitWidth, Math.max(0, field.width - x - field.rightPadding))
        text: field.placeholderText
        textFormat: Text.PlainText
        elide: Text.ElideRight
        font.family: field.font.family
        font.pixelSize: Math.max(10, field.font.pixelSize * (1 - 0.2 * field.floatProgress))
        color: field.hasQuery && field.activeFocus ? field.palette.highlight : Theme.muted(field.palette)
        Accessible.ignored: true
    }

    Row {
        id: rightControls
        anchors.right: parent.right
        anchors.rightMargin: 4
        y: field.outlineTop
        height: field.height - y
        spacing: 2

        ToolButton {
            id: clearButton
            width: 24
            height: parent.height
            padding: 0
            focusPolicy: Qt.NoFocus
            visible: field.length > 0
            text: "×"
            font.pixelSize: 18
            Accessible.name: qsTr("Clear search")
            onClicked: {
                field.clear()
                field.forceActiveFocus()
            }
        }

        Rectangle {
            width: 1
            height: 16
            anchors.verticalCenter: parent.verticalCenter
            color: Theme.divider(field.palette)
        }

        ToolButton {
            id: scopeButton
            anchors.verticalCenter: parent.verticalCenter
            implicitWidth: scopeRow.implicitWidth + 12
            height: parent.height - 6
            padding: 0
            focusPolicy: Qt.NoFocus
            hoverEnabled: true
            ToolTip.visible: hovered
            ToolTip.delay: 400
            ToolTip.text: qsTr("Search scope")
            Accessible.name: qsTr("Search scope: %1").arg(field.scopeShortLabel(field.scope))

            background: Rectangle {
                radius: 4
                color: scopeButton.down || scopeMenu.opened
                       ? Qt.alpha(field.palette.highlight, 0.22)
                       : (scopeButton.hovered ? Qt.alpha(field.palette.windowText, 0.1)
                                              : Qt.alpha(field.palette.windowText, 0.05))
            }

            contentItem: Row {
                id: scopeRow
                anchors.centerIn: parent
                spacing: 3
                Text {
                    text: field.scopeShortLabel(field.scope)
                    font.pixelSize: 12
                    font.weight: Font.Medium
                    color: field.scope !== 0 ? field.palette.highlight : field.palette.windowText
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    text: "▾"
                    font.pixelSize: 10
                    color: Theme.muted(field.palette)
                    anchors.verticalCenter: parent.verticalCenter
                }
            }

            onClicked: {
                historyPopup.close()
                scopeMenu.open()
            }

            Menu {
                id: scopeMenu
                y: scopeButton.height + 4

                MenuItem {
                    text: qsTr("Current workspace")
                    checkable: true
                    checked: field.scope === 0
                    onTriggered: field.scopeSelected(0)
                }
                MenuItem {
                    text: qsTr("All workspaces")
                    checkable: true
                    checked: field.scope === 1
                    onTriggered: field.scopeSelected(1)
                }
                MenuItem {
                    text: qsTr("Current channel")
                    checkable: true
                    checked: field.scope === 2
                    enabled: field.hasCurrentChannel
                    onTriggered: field.scopeSelected(2)
                }
                MenuItem {
                    text: qsTr("Direct messages")
                    checkable: true
                    checked: field.scope === 3
                    onTriggered: field.scopeSelected(3)
                }
            }
        }
    }

    Popup {
        id: historyPopup
        x: 0
        y: field.height + 4
        width: field.width
        padding: 6
        focus: false
        modal: false
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent

        background: Rectangle {
            radius: 8
            color: field.palette.window
            border.width: 1
            border.color: Theme.divider(field.palette)
        }

        contentItem: ColumnLayout {
            spacing: 4

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 6
                Layout.rightMargin: 4
                Label {
                    text: qsTr("Recent searches")
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                    color: Theme.muted(field.palette)
                    Layout.fillWidth: true
                }
                ToolButton {
                    text: qsTr("Clear")
                    font.pixelSize: 11
                    padding: 4
                    implicitHeight: 22
                    focusPolicy: Qt.NoFocus
                    onClicked: {
                        field.clearHistoryRequested()
                        historyPopup.close()
                    }
                }
            }

            ListView {
                id: historyList
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(contentHeight, 240)
                clip: true
                model: field.filteredHistory
                currentIndex: field.highlightedHistoryIndex
                ScrollBar.vertical: ModernScrollBar {}

                delegate: Rectangle {
                    id: historyRow
                    required property int index
                    required property string modelData
                    width: historyList.width
                    height: 32
                    radius: 5
                    color: (historyHover.hovered || index === field.highlightedHistoryIndex)
                           ? Qt.alpha(field.palette.highlight, 0.16)
                           : "transparent"

                    HoverHandler {
                        id: historyHover
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            field.text = historyRow.modelData
                            field.submitQuery(historyRow.modelData)
                        }
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 4
                        spacing: 8

                        SidebarIcon {
                            Layout.preferredWidth: 12
                            Layout.preferredHeight: 12
                            symbol: "search"
                            stroke: Theme.muted(field.palette)
                        }

                        Label {
                            Layout.fillWidth: true
                            text: historyRow.modelData
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            font.pixelSize: 13
                            color: field.palette.windowText
                        }

                        ToolButton {
                            id: removeHistoryButton
                            Layout.preferredWidth: 24
                            Layout.preferredHeight: 24
                            padding: 0
                            focusPolicy: Qt.NoFocus
                            visible: historyHover.hovered || historyRow.index === field.highlightedHistoryIndex
                            text: "×"
                            font.pixelSize: 15
                            Accessible.name: qsTr("Remove from search history")
                            onClicked: field.removeHistoryItem(historyRow.modelData)
                        }
                    }
                }
            }
        }
    }
}
