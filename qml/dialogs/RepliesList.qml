import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ".."
import "../pages"

Drawer {
    id: repliesDialog

    y: Theme.paddingMedium
    bottomMargin: Theme.paddingMedium

    edge: Qt.RightEdge
    width: Math.min(640, Math.max(360, 0.45 * window.width))
    height: window.height - Theme.paddingMedium
    property string channelName: ""
    property int parentMessageIndex: -1
    property var parentMessagesModel
    property var parentMessage
    property var modelMsg

    property alias atBottom: repliesListView.atYEnd

    function activeThreadTs() {
        if (modelMsg && modelMsg.ThreadTs && modelMsg.ThreadTs !== "") {
            return modelMsg.ThreadTs
        }
        if (modelMsg && modelMsg.SlackTimestamp) {
            return modelMsg.SlackTimestamp
        }
        return ""
    }

    onAboutToShow: {
        if (parentMessageIndex !== -1 && parentMessagesModel) {
            parentMessage = parentMessagesModel.messageAt(parentMessageIndex)
            repliesListView.model = parentMessagesModel.createThread(parentMessage)
            console.log("thread", parentMessagesModel, parentMessageIndex, activeThreadTs())
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.paddingMedium
        spacing: Theme.paddingSmall

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.paddingSmall

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0

                Label {
                    Layout.fillWidth: true
                    font.bold: true
                    font.pixelSize: Theme.fontSizeLarge
                    text: qsTr("Thread")
                }

                Label {
                    Layout.fillWidth: true
                    font.pixelSize: 12
                    opacity: 0.7
                    text: "#" + repliesDialog.channelName
                    elide: Text.ElideRight
                }
            }

            ToolButton {
                text: "✕"
                font.pixelSize: 16
                onClicked: repliesDialog.close()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: palette.mid
            opacity: 0.5
        }

        MessageListView {
            id: repliesListView
            messageInput: msgInput
            Layout.fillWidth: true
            Layout.fillHeight: true
            isReplies: true
        }

        MessageInput {
            id: msgInput
            Layout.fillWidth: true
            threadTs: repliesDialog.activeThreadTs()
            placeholder: qsTr("Reply in thread...")
            onSendMessage: function(content, blocksJson, accentColor) {
                if (parentMessage != undefined) {
                    if (updating) {
                        SlackClient.updateMessage(teamId, channel.id, content, messageSlackTime, blocksJson)
                        updating = false
                    } else {
                        SlackClient.postMessage(teamRoot.teamId, channel.id, content,
                                                repliesDialog.activeThreadTs(), blocksJson, accentColor)
                    }
                }
            }

            nickPopupVisible: channelRoot.nickPopup.visible
            onShowNickPopup: {
                channelRoot.nickPopup.visible = true
            }

            onHideNickPopup: {
                channelRoot.nickPopup.visible = false
            }
        }
    }
}
