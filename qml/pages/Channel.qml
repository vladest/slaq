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
        if (replieslist.opened) replieslist.close()
        usersTyping = []
        typingExpiry.stop()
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

    function openReplies(model, messageindex, msg, highlightReplyTs) {
        replieslist.parentMessagesModel = model
        replieslist.threadTs = msg.ThreadTs || msg.SlackTimestamp
        replieslist.parentMessageIndex = messageindex
        const isChan = channel && (channel.type === ChatsModel.Channel || channel.type === ChatsModel.Group)
        replieslist.channelName = (isChan ? "#" : "") + channelRoot.title
        replieslist.pendingReplyTs = highlightReplyTs || ""
        if (replieslist.opened) {
            replieslist.loadParentThread()
        } else {
            replieslist.open()
        }
    }

    function prepareJump(messageTs, threadTs) {
        messagesListView.prepareJump(messageTs, threadTs)
    }

    function jumpToMessage(messageTs, threadTs) {
        messagesListView.jumpToMessage(messageTs, threadTs)
    }

    readonly property string openThread: replieslist.visible ? replieslist.threadTs : ""
    readonly property string threadTypingText: typingText(openThread, true)

    function typingText(openTs, inDrawer) {
        const channelNames = []
        const replyNames = []
        for (const entry of usersTyping) {
            const inOpenThread = entry.threadTs !== "" && entry.threadTs === openTs
            if (inOpenThread !== inDrawer)
                continue
            const names = entry.threadTs && !inDrawer ? replyNames : channelNames
            if (!names.includes(entry.name))
                names.push(entry.name)
        }
        const parts = []
        if (channelNames.length)
            parts.push(qsTr("%1 typing…").arg(channelNames.join(", ")))
        if (replyNames.length)
            parts.push(qsTr("%1 replying in a thread…").arg(replyNames.join(", ")))
        return parts.join("  ·  ")
    }

    function updateTyping(name, threadTs) {
        const now = Date.now()
        const active = usersTyping.filter(entry => entry.until > now &&
                                          !(entry.name === name && entry.threadTs === threadTs))
        if (name)
            active.push({name: name, threadTs: threadTs, until: now + 5000})
        usersTyping = active
        if (active.length) {
            typingExpiry.interval = Math.max(1, active[0].until - now)
            typingExpiry.restart()
        }
    }

    Timer {
        id: typingExpiry
        onTriggered: channelRoot.updateTyping("", "")
    }

    Connections {
        target: slackClient
        function onUserTyping(teamId, channelId, userName, threadTs) {
            if (teamId === teamRoot.workspaceId && channelId === channelRoot.channel?.id)
                channelRoot.updateTyping(userName, threadTs)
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
                                    slackClient.openChannelMention(teamRoot.workspaceId, link.slice(15))
                                else if (link.startsWith("slaq://usergroup/")) {
                                    conversationInfo.close()
                                    userGroupDrawer.showFor(teamRoot.workspaceId, link.slice(17))
                                } else slackClient.openExternalUrl(link)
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

        TypingIndicator { text: settings.showTypingIndicators ? channelRoot.typingText(channelRoot.openThread, false) : "" }

        MessageInput {
            id: input

            messagesModel: messagesListView.model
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


    }

    Component.onDestruction: {
        //slackClient.setActiveWindow(teamRoot.workspaceId, "")
        if (channel == null)
            return
    }
}
