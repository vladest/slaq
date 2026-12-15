import QtQuick
import QtQuick.Controls
import ".."

Popup {
    id: bar
    property Item row: null
    property bool touchOpened: false
    property var recent: []
    property point triggerPosition
    parent: row ? row.ListView.view : null
    x: parent ? Math.max(0, Math.min(triggerPosition.x - 15, parent.width - width)) : 0
    y: parent ? Math.max(0, Math.min(parent.height - height,
                                     triggerPosition.y >= height + 6 ? triggerPosition.y - height - 6
                                                                     : triggerPosition.y + 6)) : 0
    padding: 3
    modal: false
    dim: false
    focus: false
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside | Popup.CloseMultiple

    function showFor(target, position, touch) {
        row = target
        triggerPosition = target.mapToItem(parent, position.x, position.y)
        touchOpened = touch
        recent = slackClient.recentReactions(teamRoot.workspaceId, channel.id)
        open()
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
    onClosed: row = null

    Timer {
        interval: 100
        running: bar.visible && !bar.touchOpened && !bar.row?.actionHovered && !panelHover.hovered
        onTriggered: bar.close()
    }

    background: Rectangle {
        radius: 8
        color: bar.palette.window
        border.color: Theme.divider(bar.palette)
    }
    component ActionButton: ToolButton {
        width: 30
        height: 30
        padding: 3
        ToolTip.visible: hovered
        ToolTip.delay: 500
        ToolTip.text: Accessible.name
    }

    contentItem: Row {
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
                        fillMode: Image.PreserveAspectFit
                        source: visible ? "image://emoji/" + quick.modelData : ""
                    }
                    Label {
                        anchors.centerIn: parent
                        visible: !imagesCache.isCustomEmoji(quick.modelData)
                        font.family: imagesCache.emojiFontFamily
                        font.pixelSize: 17
                        text: imagesCache.getEmojiByName(quick.modelData)
                    }
                }
                onClicked: { bar.row.react(modelData); bar.close() }
            }
        }
        ActionButton {
            text: "☺+"
            Accessible.name: qsTr("Add reaction")
            onClicked: { bar.row.pickReaction(this); bar.close() }
        }
        ActionButton {
            visible: !!bar.row && !bar.row.isReplies
            text: "💬"
            Accessible.name: qsTr("Reply in thread")
            onClicked: { bar.row.reply(); bar.close() }
        }
        ActionButton {
            visible: !!bar.row && bar.row.canEdit
            text: "✎"
            Accessible.name: qsTr("Edit message")
            onClicked: { bar.row.editMessage(); bar.close() }
        }
        ActionButton {
            visible: !!bar.row && bar.row.canEdit
            text: "🗑"
            Accessible.name: qsTr("Delete message")
            onClicked: { bar.row.removeMessage(); bar.close() }
        }
    }
}
