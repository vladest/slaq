import QtQuick
import QtQuick.Controls
import ".."

Popup {
    id: bar
    property Item row: null
    property bool touchOpened: false
    property var recent: []
    property real anchorX: 0
    property real anchorY: 0

    readonly property bool selecting: !!row && !!parent && parent.selectingRow === row

    parent: row ? row.ListView.view : null
    x: anchorX
    y: anchorY
    padding: 5
    modal: false
    dim: false
    focus: false
    closePolicy: selecting
                 ? Popup.CloseOnEscape
                 : (Popup.CloseOnEscape | Popup.CloseOnPressOutside | Popup.CloseMultiple)

    function updatePosition() {
        if (!row || !parent)
            return
        // Anchor to the top-right corner of the message's readable column, clamped inside the viewport
        const contentRightLocal = Math.min(row.width - 8, 12 + row.textIndent + Theme.maxMessageTextWidth)
        const topOffsetLocal = row.unreadSeparatorHeight > 0 ? row.unreadSeparatorHeight + 2 : 0
        const topRight = row.mapToItem(parent, contentRightLocal, topOffsetLocal)
        const barW = Math.max(implicitWidth, width)
        const barH = Math.max(implicitHeight, height)
        const margin = 8
        const scrollbarReserve = 12
        const rightLimit = Math.max(margin, parent.width - barW - margin - scrollbarReserve)
        anchorX = Math.max(margin, Math.min(topRight.x - barW, rightLimit))
        anchorY = Math.max(4, Math.min(parent.height - barH - 4, topRight.y - 4))
    }

    function showFor(target, touch) {
        if (!target)
            return
        row = target
        touchOpened = touch
        recent = slackClient.recentReactions(teamRoot.workspaceId, channel.id)
        updatePosition()
        open()
        Qt.callLater(updatePosition)
    }

    onOpened: updatePosition()
    onWidthChanged: if (visible) updatePosition()
    onHeightChanged: if (visible) updatePosition()
    onImplicitWidthChanged: if (visible) updatePosition()
    onImplicitHeightChanged: if (visible) updatePosition()

    Connections {
        target: bar.parent
        enabled: bar.visible && !!bar.parent
        function onWidthChanged() { bar.updatePosition() }
        function onHeightChanged() { bar.updatePosition() }
        function onContentYChanged() { bar.updatePosition() }
    }

    Connections {
        target: bar.row
        enabled: bar.visible && !!bar.row
        function onYChanged() { bar.updatePosition() }
        function onHeightChanged() { bar.updatePosition() }
        function onWidthChanged() { bar.updatePosition() }
    }

    Connections {
        target: slackClient
        enabled: bar.visible
        function onRecentReactionsChanged(teamId, channelId, names) {
            if (teamId === teamRoot.workspaceId && channelId === channel?.id)
                bar.recent = names
        }
    }

    onRowChanged: if (!row) close()
    onClosed: {
        if (parent && parent.selectingRow === row)
            parent.exitSelectionMode()
        row = null
    }

    Timer {
        interval: 220
        running: bar.visible && !bar.touchOpened && !bar.selecting && !bar.row?.actionHovered && !panelHover.hovered
        onTriggered: bar.close()
    }

    background: Rectangle {
        radius: 10
        color: Theme.dark(bar.palette) ? "#23252a" : "#ffffff"
        border.width: 1
        border.color: Theme.dark(bar.palette) ? "#454850" : "#c8ccd4"
    }

    component ActionButton: ToolButton {
        id: actionBtn
        width: 36
        height: 36
        padding: 4
        hoverEnabled: true
        ToolTip.visible: hovered
        ToolTip.delay: 400
        ToolTip.text: Accessible.name
        background: Rectangle {
            radius: 6
            color: actionBtn.checked
                   ? "#1d9bd1"
                   : (actionBtn.down
                      ? (Theme.dark(bar.palette) ? "#3a3d45" : "#d8dde6")
                      : (actionBtn.hovered
                         ? (Theme.dark(bar.palette) ? "#31343b" : "#e8ecf2")
                         : "transparent"))
        }
    }

    contentItem: Row {
        spacing: 2
        HoverHandler { id: panelHover }

        Repeater {
            model: bar.recent
            ActionButton {
                required property string modelData
                id: quick
                Accessible.name: qsTr("React with :%1:").arg(modelData)
                contentItem: Item {
                    Image {
                        visible: imagesCache.isCustomEmoji(quick.modelData)
                        anchors.fill: parent
                        anchors.margins: 2
                        fillMode: Image.PreserveAspectFit
                        source: visible ? "image://emoji/" + quick.modelData : ""
                    }
                    Label {
                        anchors.centerIn: parent
                        visible: !imagesCache.isCustomEmoji(quick.modelData)
                        font.family: imagesCache.emojiFontFamily
                        font.pixelSize: 20
                        text: imagesCache.getEmojiByName(quick.modelData)
                    }
                }
                onClicked: { bar.row.react(modelData); bar.close() }
            }
        }

        ActionButton {
            id: addReactionBtn
            Accessible.name: qsTr("Add reaction")
            contentItem: Label {
                anchors.centerIn: parent
                text: "☺+"
                color: Theme.primary(bar.palette)
                font.pixelSize: 16
                font.bold: true
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            onClicked: { bar.row.pickReaction(this); bar.close() }
        }

        // High-contrast Reply in Thread icon (speech bubble with lines)
        ActionButton {
            id: threadBtn
            visible: !!bar.row && !bar.row.isReplies
            Accessible.name: qsTr("Reply in thread")
            contentItem: Item {
                Canvas {
                    id: threadCanvas
                    anchors.centerIn: parent
                    width: 20
                    height: 20
                    property color strokeColor: Theme.primary(bar.palette)
                    onStrokeColorChanged: requestPaint()
                    onPaint: {
                        var ctx = getContext("2d")
                        ctx.reset()
                        ctx.strokeStyle = strokeColor
                        ctx.fillStyle = strokeColor
                        ctx.lineWidth = 1.8
                        ctx.lineCap = "round"
                        ctx.lineJoin = "round"
                        // Rounded speech bubble
                        ctx.beginPath()
                        ctx.moveTo(4.5, 3)
                        ctx.lineTo(15.5, 3)
                        ctx.quadraticCurveTo(18, 3, 18, 5.5)
                        ctx.lineTo(18, 12.5)
                        ctx.quadraticCurveTo(18, 15, 15.5, 15)
                        ctx.lineTo(8.5, 15)
                        ctx.lineTo(4.5, 18)
                        ctx.lineTo(4.5, 15)
                        ctx.quadraticCurveTo(2, 15, 2, 12.5)
                        ctx.lineTo(2, 5.5)
                        ctx.quadraticCurveTo(2, 3, 4.5, 3)
                        ctx.closePath()
                        ctx.stroke()
                        // Two horizontal reply lines inside bubble
                        ctx.beginPath()
                        ctx.moveTo(5.5, 7.5)
                        ctx.lineTo(14.5, 7.5)
                        ctx.moveTo(5.5, 11)
                        ctx.lineTo(11.8, 11)
                        ctx.stroke()
                    }
                }
            }
            onClicked: { bar.row.reply(); bar.close() }
        }

        // Latched text selection mode toggle (switches ListView from swipe-scroll to text selection)
        ActionButton {
            id: selectModeBtn
            checkable: true
            checked: bar.selecting
            Accessible.name: checked ? qsTr("Exit text selection mode") : qsTr("Select text")
            contentItem: Item {
                Canvas {
                    id: selectCanvas
                    anchors.centerIn: parent
                    width: 20
                    height: 20
                    property color fgColor: selectModeBtn.checked ? "#ffffff" : Theme.primary(bar.palette)
                    onFgColorChanged: requestPaint()
                    onPaint: {
                        var ctx = getContext("2d")
                        ctx.reset()
                        ctx.strokeStyle = fgColor
                        ctx.fillStyle = fgColor
                        ctx.lineWidth = 1.8
                        ctx.lineCap = "round"
                        // I-beam text cursor
                        ctx.beginPath()
                        ctx.moveTo(4.5, 3.5)
                        ctx.lineTo(9.5, 3.5)
                        ctx.moveTo(7, 3.5)
                        ctx.lineTo(7, 16.5)
                        ctx.moveTo(4.5, 16.5)
                        ctx.lineTo(9.5, 16.5)
                        // Highlighted text lines on the right
                        ctx.moveTo(11.5, 6.5)
                        ctx.lineTo(17.5, 6.5)
                        ctx.moveTo(11.5, 10)
                        ctx.lineTo(16.5, 10)
                        ctx.moveTo(11.5, 13.5)
                        ctx.lineTo(15, 13.5)
                        ctx.stroke()
                    }
                }
            }
            onClicked: {
                if (!bar.parent || !bar.row)
                    return
                if (bar.selecting) {
                    bar.parent.exitSelectionMode()
                } else {
                    bar.parent.enterSelectionMode(bar.row)
                }
            }
        }

        ActionButton {
            id: editBtn
            visible: !!bar.row && bar.row.canEdit
            Accessible.name: qsTr("Edit message")
            contentItem: Label {
                anchors.centerIn: parent
                text: "✎"
                color: Theme.primary(bar.palette)
                font.pixelSize: 18
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            onClicked: { bar.row.editMessage(); bar.close() }
        }

        ActionButton {
            id: deleteBtn
            visible: !!bar.row && bar.row.canEdit
            Accessible.name: qsTr("Delete message")
            contentItem: Label {
                anchors.centerIn: parent
                text: "🗑"
                color: deleteBtn.hovered ? "#ff5c6c" : Theme.primary(bar.palette)
                font.pixelSize: 17
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            onClicked: { bar.row.removeMessage(); bar.close() }
        }
    }
}
