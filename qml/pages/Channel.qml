import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.iskrembilen 1.0
import SlackComponents 1.0

import ".."
import "../dialogs"
import "../components"

Page {
    id: channelRoot

    objectName: "channelPage"

    property Chat channel: null

    property var usersTyping: []
    onChannelChanged: {
        usersTyping = []
        input.hideNickPopup()
        if (channelRoot.channel !== null) {
            title = (channel.type === ChatsModel.Conversation ||
                     channel.type === ChatsModel.MultiUserConversation ||
                     channel.type === ChatsModel.Group)
                    && channel.readableName !== "" ? channel.readableName : channel.name
            console.log("channel", channel.id, channel.name, channel.readableName, channel.isPrivate, channel.type)
            setChannelActive()
            messagesListView.loadMessages()
        }
    }

    function setChannelActive() {
        if (channel == null)
            return
        console.log("channel active", channelRoot.title);
        slackClient.setActiveWindow(teamRoot.workspaceId, channelRoot.channel.id);
        if (!replieslist.visible) input.messageInput.forceActiveFocus()
        messagesListView.markLatest()
    }

    function openReplies(model, messageindex, msg) {
        replieslist.parentMessagesModel = model
        replieslist.modelMsg = msg
        replieslist.parentMessageIndex = messageindex
        replieslist.channelName = channel.name
        replieslist.open()
    }

    Connections {
        target: slackClient
        function onUserTyping(teamId, channelId, userName) {
            if (channelRoot.channel == null) {
                return
            }

            if (teamRoot.workspaceId === teamId && channelId === channelRoot.channel.id) {
                if (usersTyping.indexOf(userName) === -1) {
                    usersTyping.push(userName)
                }
                if (usersTyping.length > 0) {
                    userTypingLabel.text = "User(s) " + usersTyping.join(", ") + " typing..."
                    removeDelayTimer.restart()
                }
            }
        }
    }

    header: Rectangle {
        implicitHeight: 46
        color: window.palette.window
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            spacing: 8
            Label {
                Layout.fillWidth: true
                text: (channel && (channel.type === ChatsModel.Channel || channel.type === ChatsModel.Group) ? "#" : "") + channelRoot.title
                font.pixelSize: 17
                font.bold: true
                color: Theme.primary(palette)
                elide: Text.ElideRight
            }
            SidebarIcon {
                visible: channel && channel.memberCount >= 0
                symbol: "members"
                stroke: Theme.muted(window.palette)
            }
            Label {
                visible: channel && channel.memberCount >= 0
                text: channel ? channel.memberCount : ""
                color: Theme.muted(palette)
                Accessible.name: qsTr("%1 members").arg(text)
            }
            ToolButton {
                id: infoButton
                Layout.preferredWidth: 28
                Layout.preferredHeight: 28
                Accessible.name: qsTr("Conversation info")
                ToolTip.visible: hovered
                ToolTip.text: Accessible.name
                contentItem: Item {
                    SidebarIcon { anchors.centerIn: parent; symbol: "info"; stroke: Theme.muted(window.palette) }
                }
                onClicked: conversationInfo.open()
                Popup {
                    id: conversationInfo
                    width: Math.min(320, channelRoot.width - 32)
                    x: infoButton.width - width
                    y: infoButton.height
                    padding: 12
                    contentItem: Column {
                        spacing: 8
                        Label { text: channelRoot.title; font.bold: true; width: parent.width; wrapMode: Text.Wrap }
                        SlaqTextTooltips {
                            width: parent.width
                            visible: text.length > 0
                            chat: channelsList.channelModel
                            text: channel ? channel.topic : ""
                            itemFocusOnUnselect: input.messageInput
                            function handleLink(link) {
                                if (link.startsWith("slaq://channel/"))
                                    slackClient.joinChannel(teamRoot.workspaceId, link.slice(15))
                                else slackClient.openExternalUrl(link)
                            }
                        }
                        Label { width: parent.width; visible: text.length > 0; wrapMode: Text.Wrap; textFormat: Text.PlainText; text: channel ? channel.purpose : "" }
                    }
                }
            }
        }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.divider(window.palette) }
    }

    RepliesList {
        id: replieslist
        onClosed: if (input.enabled && channelRoot.visible) input.messageInput.forceActiveFocus()
    }

    contentItem: ColumnLayout {
        width: parent.width
        spacing: Theme.paddingSmall

        MessageListView {
            id: messagesListView
            Layout.fillHeight: true
            Layout.fillWidth: true
            messageInput: input

            onLoadCompleted: {
                loaderIndicator.visible = false
            }

            onLoadStarted: {
                loaderIndicator.visible = true
            }


        }

        MessageInput {
            id: input

            onUpPressed: {
                messagesListView.currentIndex = 0
                var myListItemObject = messagesListView.currentItem
                if (myListItemObject !== null) {
                    myListItemObject.editMessage()
                }
            }

            enabled: messagesListView.inputEnabled && !replieslist.visible
            placeholder: channel != null ? qsTr("Message #%1").arg(channel.name) : qsTr("Message...")
            onSendMessage: function(content, blocksJson, accentColor) {
                if (updating) {
                    slackClient.updateMessage(teamRoot.workspaceId, channel.id, content, messageSlackTime, blocksJson)
                    updating = false
                } else {
                    slackClient.postMessage(teamRoot.workspaceId, channel.id, content, "", blocksJson, accentColor)
                }
            }


        }

        Label {
            id: userTypingLabel
            visible: text.length > 0
            Layout.fillWidth: true
            Layout.bottomMargin: Theme.paddingSmall
            font.pixelSize: Theme.fontSizeSmall
            Timer {
                id: removeDelayTimer
                interval: 2000
                onTriggered: {
                    userTypingLabel.text = ""
                    usersTyping = []
                }
            }
        }
    }

    Component.onDestruction: {
        //slackClient.setActiveWindow(teamRoot.workspaceId, "")
        if (channel == null)
            return
    }
}
