import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

import ".."
import "../components"

import com.iskrembilen 1.0

ListView {
    id: listView

    ScrollBar.vertical: ModernScrollBar { }

    function setIndex(ind) {
        currentIndex = ind
    }
    interactive: true
    clip: true

    function leave(chatType, channelId, channelName) {
        switch (chatType) {
        case ChatsModel.Channel:
            SlackClient.leaveChannel(teamRoot.teamId, channelId)
            break

        case ChatsModel.Group:
        case ChatsModel.MultiUserConversation:
        case ChatsModel.Conversation:
            leaveDialog.name = channelName
            leaveDialog.channelId = channelId
            leaveDialog.teamId = teamRoot.teamId
            leaveDialog.open()
            break
        }
    }

    function archive(chatType, channelId, channelName) {
        switch (chatType) {
        case ChatsModel.Channel:
            archiveDialog.name = channelName
            archiveDialog.channelId = channelId
            archiveDialog.teamId = teamRoot.teamId
            archiveDialog.open()
            break
        }
    }
    section {
        property: "Section"
        criteria: ViewSection.FullString
        delegate: Label {
            text: section
            padding: Theme.paddingMedium
            background: Item {
                width: listView.width

                EmojiRoundButton {
                    visible: section !== qsTr("Starred")
                    width: parent.height / 1.1
                    height: parent.height / 1.1
                    padding: 0
                    iconPixelSize: 18
                    flat: true
                    Material.elevation: 0
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.right: parent.right
                    anchors.rightMargin: listView.ScrollBar.vertical.width + Theme.paddingSmall
                    text: "➕"
                    onClicked: {
                        if (section == qsTr("Channels")) {
                            teamRoot.chatSelect.state = "channels"
                        } else {
                            teamRoot.chatSelect.state = "users"
                        }
                        teamRoot.chatSelect.open()
                    }
                }
            }
        }
    }

    Timer {
        id: chatChangeTimer
        interval: 1
        repeat: false
        property string channelId: ""
        onTriggered: {
            console.time("switching_channel")
            var channel = SlackClient.getChannel(teamRoot.teamId, channelId);
            console.warn("got channel", channel.name)
            pageStack.loadChannel(channel)
        }
    }

    delegate: SwipeDelegate {
        id: delegate
        text: model.Name
        hoverEnabled: true
        highlighted: teamRoot.currentChannelId === model.Id
        readonly property bool hasUnread: model.HasUnreads || model.UnreadCountDisplay > 0 || model.UnreadCount > 0 || model.UnreadCountPersonal > 0
        readonly property int badgeCount: model.Type === ChatsModel.Conversation
                                          ? Math.max(model.UnreadCountDisplay, model.UnreadCountPersonal, model.UnreadCount)
                                          : model.UnreadCountPersonal
        spacing: Theme.paddingSmall
        swipe.enabled: true
        contentItem: RowLayout {
            spacing: Theme.paddingSmall

            Image {
                source: model.PresenceIcon
                Layout.preferredWidth: 18
                Layout.preferredHeight: 18
                sourceSize: Qt.size(18, 18)
                fillMode: Image.PreserveAspectFit
                Layout.alignment: Qt.AlignVCenter
            }

            Label {
                text: model.Name
                elide: Text.ElideRight
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                font.bold: delegate.hasUnread
                font.weight: delegate.hasUnread ? Font.Bold : Font.Normal
                opacity: (delegate.hasUnread || delegate.highlighted) ? 1.0 : 0.78
            }

            Rectangle {
                visible: delegate.badgeCount > 0
                Layout.alignment: Qt.AlignVCenter
                Layout.preferredHeight: 18
                Layout.preferredWidth: Math.max(22, unreadBadgeText.implicitWidth + 10)
                radius: height / 2
                color: "#e01e5a"

                Label {
                    id: unreadBadgeText
                    anchors.centerIn: parent
                    color: "#ffffff"
                    font.pixelSize: 11
                    font.bold: true
                    text: delegate.badgeCount > 99 ? "99+" : delegate.badgeCount
                }
            }
        }
        swipe.right: EmojiRoundButton {
            id: leaveLabel
            text: "⤿"
            padding: 12
            height: parent.height
            anchors.right: parent.right

            SwipeDelegate.onClicked: {
                swipe.close()
                leave(model.Type, model.Id, model.Name)
            }

            background: Rectangle {
                color: leaveLabel.SwipeDelegate.pressed ? Qt.darker("tomato", 1.1) : "tomato"
            }
        }
        swipe.left: EmojiRoundButton {
            id: deleteLabel
            enabled: model.Type === ChatsModel.Channel
            text: "\uD83D\uDDD1"
            height: parent.height
            anchors.left: parent.left

            SwipeDelegate.onClicked: {
                swipe.close()
                archive(model.Type, model.Id, model.Name)
            }

            background: Rectangle {
                color: deleteLabel.SwipeDelegate.pressed ? Qt.darker("tomato", 1.1) : "tomato"
            }
        }

        width: listView.width

        onClicked: {
            if (model.Id === SlackClient.lastChannel(teamRoot.teamId)) {
                console.warn("Clicked on same channel")
                return
            }
            SlackClient.setActiveWindow(teamRoot.teamId, model.Id)
            chatChangeTimer.channelId = model.Id
            chatChangeTimer.start()
        }

        property bool hasActions: model.Type === ChatsModel.Channel || model.Type === ChatsModel.Conversation
        onPressAndHold: actionsMenu.popup()

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.RightButton
            onClicked: actionsMenu.popup()
        }

        Menu {
            id: actionsMenu

            MenuItem {
                text: model.IsStarred ? qsTr("Remove from Starred") : qsTr("Add to Starred")
                onTriggered: SlackClient.setConversationStar(teamRoot.teamId, model.Id, !model.IsStarred)
            }

            MenuItem {
                visible: delegate.hasActions
                text: model.Type === ChatsModel.Channel ? qsTr("Leave") : qsTr("Close")
                onClicked: {
                    leave(model.Type, model.Id, model.Name)
                }
            }
        }
    }
}
