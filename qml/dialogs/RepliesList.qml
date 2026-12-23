import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ".."
import "../pages"
import "../components"

PanelDrawer {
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
    property string threadTs: ""
    property string pendingReplyTs: ""

    property alias atBottom: repliesListView.atYEnd

    function loadParentThread() {
        if (parentMessageIndex !== -1 && parentMessagesModel) {
            parentMessage = parentMessagesModel.messageAt(parentMessageIndex)
            repliesListView.model = parentMessagesModel.createThread(parentMessage)
            console.log("thread", parentMessagesModel, parentMessageIndex, threadTs)
            if (pendingReplyTs.length > 0) {
                repliesListView.jumpToReply(pendingReplyTs)
                pendingReplyTs = ""
            }
        }
    }

    onOpened: msgInput.messageInput.forceActiveFocus()

    onAboutToShow: loadParentThread()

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
                    text: repliesDialog.channelName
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

        TypingIndicator { text: channelRoot.threadTypingText }

        MessageInput {
            id: msgInput
            messagesModel: repliesListView.model
            enabled: repliesDialog.visible
            Layout.fillWidth: true
            threadTs: repliesDialog.threadTs
            placeholder: qsTr("Reply in thread...")
            onSendMessage: function(content, blocksJson, accentColor) {
                if (parentMessage != undefined) {
                    if (updating) {
                        slackClient.updateMessage(teamRoot.workspaceId, channel.id, content, messageSlackTime, blocksJson)
                        updating = false
                    } else {
                        slackClient.postMessage(teamRoot.workspaceId, channel.id, content,
                                                repliesDialog.threadTs, blocksJson, accentColor)
                    }
                }
            }


        }
    }
}
