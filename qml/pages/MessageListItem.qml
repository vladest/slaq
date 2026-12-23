import QtQuick
import QtQuick.Controls
import QtQuick.Window
import QtQuick.Layouts

import SlackComponents 1.0

import ".."
import "../components"

MouseArea {
    id: itemDelegate
    height: column.implicitHeight
    hoverEnabled: true
    cursorShape: isSearchResult ? Qt.PointingHandCursor : Qt.ArrowCursor
    property bool isSearchResult: false
    property bool isReplies: false
    property bool highlighted: false
    property bool emojiSelectorCalled: false

    property var messagesModel: model
    property int firstUnreadIndex: -1
    readonly property bool showUnreadDivider: !isSearchResult && !isReplies
                                              && firstUnreadIndex >= 0
                                              && index === firstUnreadIndex
    readonly property bool sameuser: !showUnreadDivider && model.SameUser

    readonly property int textIndent: 48
    property var messageInput: null
    property string messageWorkspaceId: teamRoot.workspaceId
    readonly property var messageChatModel: isSearchResult ? slackClient.chatsModel(messageWorkspaceId) : channelsList.channelModel

    property var actionBar: null
    readonly property bool canEdit: !isSearchResult && !!model.User && model.User.userId === teamRoot.teamClient.teamInfo().selfId
    readonly property bool actionHovered: actionHover.hovered
    readonly property bool selecting: !!ListView.view && ListView.view.selectingRow === itemDelegate
    readonly property bool actionHighlighted: actionHovered || selecting || (!!actionBar && actionBar.visible && actionBar.row === itemDelegate)
    readonly property real unreadSeparatorHeight: unreadSeparator.visible ? unreadSeparator.height : 0

    HoverHandler {
        id: actionHover
        enabled: !!itemDelegate.actionBar
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
    }
    Timer {
        interval: 180
        running: itemDelegate.actionHovered
                 && !!itemDelegate.ListView.view
                 && !itemDelegate.ListView.view.moving
                 && !itemDelegate.ListView.view.selectingRow
        onTriggered: itemDelegate.actionBar.showFor(itemDelegate, false)
    }
    TapHandler {
        enabled: !!itemDelegate.actionBar && !itemDelegate.selecting
        acceptedDevices: PointerDevice.TouchScreen | PointerDevice.Stylus
        longPressThreshold: 0.45
        onLongPressed: itemDelegate.actionBar.showFor(itemDelegate, true)
    }
    onPressed: function(mouse) {
        if (ListView.view && ListView.view.selectingRow && ListView.view.selectingRow !== itemDelegate) {
            ListView.view.exitSelectionMode()
        }
        mouse.accepted = isSearchResult && !selecting
    }
    function react(name) {
        if (name)
            slackClient.addReaction(teamRoot.workspaceId, channel.id, model.SlackTimestamp, name)
    }
    function pickReaction(anchor) {
        const point = anchor.mapToItem(emojiSelector.parent, 0, 0)
        emojiSelector.x = point.x
        emojiSelector.y = point.y - emojiSelector.height
        emojiSelector.state = "reaction"
        emojiSelector.callerTeam = teamRoot.workspaceId
        emojiSelectorCalled = true
        emojiSelector.open()
    }
    function reply() {
        channelRoot.openReplies(itemDelegate.ListView.view.model, index, model)
    }
    function removeMessage() {
        teamRoot.deleteMessage(channel.id, model.SlackTimestamp)
    }

    function openAppMessage() {
        slackClient.openMessageInSlack(messageWorkspaceId, model.MessageChannelId, model.SlackTimestamp)
    }

    function editMessage() {
        if (model.User !== null && model.User.userId === teamRoot.teamClient.teamInfo().selfId) {
            if (messageInput.updating === true) {
                messageInput.updating = false
                messageInput.loadForEdit("")
            } else {
                messageInput.beginEdit(model.SlackTimestamp, model.OriginalText)
            }
        }
    }

    Connections {
        target: emojiSelector
        enabled: itemDelegate.emojiSelectorCalled
        function onEmojiSelected(emoji) {
            emojiSelectorCalled = false
            if (emojiSelector.state === "reaction" && emoji !== "") {
                itemDelegate.react(imagesCache.getNameByEmoji(emoji))
            }
        }
    }

    Rectangle {
        id: rowHighlight
        x: 4
        y: itemDelegate.unreadSeparatorHeight
        width: Math.min(Math.max(1, itemDelegate.width - 8), 12 + itemDelegate.textIndent + Theme.maxMessageTextWidth + 12)
        height: Math.max(0, itemDelegate.height - itemDelegate.unreadSeparatorHeight)
        radius: 8
        color: itemDelegate.highlighted
               ? (Theme.dark(window.palette) ? "#3b341b" : "#fff3c4")
               : (itemDelegate.selecting
                  ? (Theme.dark(window.palette) ? "#242c37" : "#e6f2fa")
                  : ((itemDelegate.actionHighlighted || (itemDelegate.isSearchResult && itemDelegate.containsMouse))
                     ? (Theme.dark(window.palette) ? "#1e2024" : "#f2f4f7")
                     : "transparent"))
        border.width: (itemDelegate.selecting || itemDelegate.highlighted) ? 1 : 0
        border.color: itemDelegate.highlighted
                      ? "#e0a800"
                      : (itemDelegate.selecting ? "#1d9bd1" : "transparent")
        Behavior on color { ColorAnimation { duration: 200 } }
    }

    Column {
        id: column
        height: implicitHeight
        x: 12
        width: Math.max(1, parent.width - 24)

        RowLayout {
            id: unreadSeparator
            visible: itemDelegate.showUnreadDivider
            width: parent.width
            height: visible ? implicitHeight : 0
            spacing: Theme.paddingSmall

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                Layout.alignment: Qt.AlignVCenter
                color: "#e01e5a"
            }

            Label {
                text: qsTr("New")
                color: "#e01e5a"
                font.pixelSize: 12
                font.weight: Font.DemiBold
                topPadding: 4
                bottomPadding: 4
                rightPadding: Theme.paddingSmall
            }
        }

        Row {
            width: parent.width
            height: implicitHeight
            spacing: 12
            topPadding: sameuser ? 4 : 10
            leftPadding: sameuser && !(isReplies && model.ThreadIsParentMessage) ? itemDelegate.textIndent : 0

            RoundedAvatar {
                id: avatarImage
                ProfileHoverHandler { user: model.User }
                name: model.User ? model.User.fullName || model.User.username : ""
                visible: !sameuser || (isReplies && model.ThreadIsParentMessage)
                height: 36
                width: 36
                source: visible && model.User !== null && model.User.avatarUrl.toString().length > 0
                        ? "image://emoji/slack/" + model.User.avatarUrl
                        : ""
            }

            Column {
                id: columnText
                height: implicitHeight
                width: Math.max(1, parent.width - itemDelegate.textIndent)
                spacing: 2

                Item {
                    width: parent.width
                    implicitHeight: Math.max(20, headerRow.implicitHeight)
                    height: implicitHeight
                    RowLayout {
                        id: headerRow
                        width: parent.width
                        spacing: 8
                        Label {
                            id: nameLabel
                            Layout.maximumWidth: Math.max(48, headerRow.width - 85)
                            elide: Text.ElideRight
                            text: model.User ? model.User.fullName || model.User.username : qsTr("Unknown user")
                            font.pixelSize: 15
                            font.bold: true
                            color: Theme.primary(palette)
                            ProfileHoverHandler { user: model.User }
                            TapHandler {
                                enabled: !itemDelegate.isSearchResult && !!itemDelegate.messageInput
                                onTapped: if (model.User && itemDelegate.messageInput) itemDelegate.messageInput.insertMention(model.User.username)
                            }
                        }
                        Label {
                            visible: !!model.User?.isBot
                            text: qsTr("APP")
                            font.pixelSize: 10
                            color: Theme.secondary(palette)
                        }
                        Label {
                            text: Qt.formatTime(model.Time, settings.use24HourClock ? "HH:mm" : "h:mm AP")
                            font.pixelSize: 12
                            color: Theme.secondary(palette)
                            ToolTip.visible: timeHover.hovered
                            ToolTip.text: Qt.formatDateTime(model.Time, "yyyy-MM-dd HH:mm:ss")
                            HoverHandler { id: timeHover }
                        }
                        UserStatusEmoji {
                            Layout.preferredWidth: 16
                            Layout.preferredHeight: 16
                            user: model.User
                            visible: !!model.User && model.User.statusEmoji.length > 0
                        }
                        Label {
                            id: channelLabel
                            enabled: isSearchResult
                            visible: isSearchResult && text.length > 0
                            text: model.ChannelName
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            color: Theme.secondary(palette)
                            elide: Text.ElideRight
                            Layout.maximumWidth: 220
                        }
                        Item { Layout.fillWidth: true }
                    }
                }
                MessageBody {
                    id: contentLabel
                    width: Math.min(parent.width, Theme.maxMessageTextWidth)
                    message: model.Text
                    chatModel: itemDelegate.messageChatModel
                    focusTarget: messageInput
                    edited: model.IsChanged
                    action: model.Subtype === "me_message"
                    selectionEnabled: itemDelegate.selecting
                }
                AppMessageContent {
                    width: Math.min(parent.width, Theme.maxMessageTextWidth)
                    parts: model.AppParts
                    chatModel: itemDelegate.messageChatModel
                    focusTarget: itemDelegate.messageInput || null
                    selectionEnabled: itemDelegate.selecting
                    onOpenInSlack: itemDelegate.openAppMessage()
                }
            }
        }

        Item {
            height: visible ? Theme.paddingMedium : 0
            width: height
            visible: contentLabel.visible && (fileSharesRepeater.count > 0 || attachmentRepeater.count > 0 || huddleRepeater.count > 0 || bareYoutubeLoader.active)
        }

        Column {
            width: parent.width
            leftPadding: itemDelegate.textIndent
            height: implicitHeight
            Repeater {
                id: fileSharesRepeater
                model: FileShares

                delegate: FileViewer {
                    expandedImageWidth: isReplies ? repliesListView.width : msgListView.width
                    fileshare: FileShares[index]
                }
            }
        }

        Column {
            width: parent.width
            height: implicitHeight
            leftPadding: itemDelegate.textIndent
            spacing: 8

            Repeater {
                id: attachmentRepeater
                model: itemDelegate.messagesModel.Attachments

                delegate: Attachment {
                    required property var modelData
                    width: Math.max(1, column.width - itemDelegate.textIndent)
                    attachment: modelData ?? null
                    chatModel: itemDelegate.messageChatModel
                    selectionEnabled: itemDelegate.selecting
                    onOpenInSlack: itemDelegate.openAppMessage()
                }
            }

            Repeater {
                id: huddleRepeater
                model: itemDelegate.messagesModel.HuddleLinks

                delegate: Button {
                    required property string modelData
                    text: qsTr("Join huddle")
                    ToolTip.visible: hovered
                    ToolTip.text: modelData
                    onClicked: slackClient.openExternalUrl(modelData)
                }
            }

            // Fallback inline YouTube preview when Slack did not attach an unfurl (e.g. thread replies or repeated links)
            Loader {
                id: bareYoutubeLoader
                readonly property string bareVideoId: (attachmentRepeater.count === 0 && model.OriginalText)
                                                      ? youtubeParser.parseVideoId(model.OriginalText)
                                                      : ""
                active: bareVideoId.length > 0
                visible: active
                width: active ? Math.min(480, Math.max(240, column.width - itemDelegate.textIndent)) : 0
                height: active ? Math.round(width * 9 / 16) : 0
                sourceComponent: YoutubePreviewCard {
                    youtubeId: bareYoutubeLoader.bareVideoId
                    activeChannel: (typeof teamRoot === "undefined" || typeof channel === "undefined")
                                   ? true
                                   : (teamRoot != null && channel != null
                                      && navigationState.currentChannelId === channel.id
                                      && teamRoot.workspaceId === navigationState.teamId)
                }
            }
        }

        Item {
            height: visible ? 6 : 0
            width: 1
            visible: reactionsRepeater.count > 0
        }

        Flow {
            id: reactionsFlow
            visible: reactionsRepeater.count > 0
            width: parent.width - itemDelegate.textIndent
            x: itemDelegate.textIndent
            spacing: 6

            Repeater {
                id: reactionsRepeater
                model: Reactions

                Reaction {
                    reaction: Reactions[index]
                    selfUserId: teamRoot.teamClient.teamInfo().selfId
                }
            }

            AbstractButton {
                id: addReactionPill
                visible: !isSearchResult && reactionsRepeater.count > 0
                implicitWidth: 34
                implicitHeight: 26
                padding: 0
                hoverEnabled: true
                ToolTip.visible: hovered
                ToolTip.delay: 400
                ToolTip.text: qsTr("Add reaction")

                contentItem: Label {
                    text: "☺+"
                    font.pixelSize: 13
                    font.weight: Font.Medium
                    color: addReactionPill.palette.windowText
                    opacity: addReactionPill.hovered ? 0.95 : 0.72
                    verticalAlignment: Text.AlignVCenter
                    horizontalAlignment: Text.AlignHCenter
                }

                background: Rectangle {
                    radius: height / 2
                    color: addReactionPill.hovered
                           ? Qt.rgba(addReactionPill.palette.windowText.r, addReactionPill.palette.windowText.g, addReactionPill.palette.windowText.b, 0.14)
                           : Qt.rgba(addReactionPill.palette.windowText.r, addReactionPill.palette.windowText.g, addReactionPill.palette.windowText.b, 0.08)
                    border.width: 1
                    border.color: addReactionPill.hovered
                                  ? Qt.rgba(addReactionPill.palette.windowText.r, addReactionPill.palette.windowText.g, addReactionPill.palette.windowText.b, 0.22)
                                  : "transparent"
                }

                HoverHandler {
                    cursorShape: Qt.PointingHandCursor
                }

                onClicked: itemDelegate.pickReaction(addReactionPill)
            }
        }

        Item {
            height: visible ? 6 : 0
            width: 1
            visible: ThreadReplyCount > 0 && !isReplies
        }

        Rectangle {
            id: repliesBar
            visible: ThreadReplyCount > 0 && !isReplies
            x: itemDelegate.textIndent
            width: Math.min(parent.width - itemDelegate.textIndent,
                            Math.max(replySummary.implicitWidth + lastReply.implicitWidth + 24, 220))
            height: visible ? Math.max(32, repliesRow.implicitHeight + 8) : 0
            radius: 6
            color: repliesMouse.containsMouse
                   ? Qt.rgba(window.palette.windowText.r, window.palette.windowText.g, window.palette.windowText.b, 0.08)
                   : "transparent"
            border.width: 1
            border.color: repliesMouse.containsMouse
                          ? Qt.rgba(window.palette.windowText.r, window.palette.windowText.g, window.palette.windowText.b, 0.16)
                          : "transparent"

            Behavior on color { ColorAnimation { duration: 100 } }
            Behavior on border.color { ColorAnimation { duration: 100 } }

            property int messagesIndex: index
            property var messagesModel: model

            Flow {
                id: repliesRow
                width: Math.max(0, parent.width - 8)
                anchors.verticalCenter: parent.verticalCenter
                anchors.left: parent.left
                anchors.leftMargin: 4
                spacing: 8

                Row {
                    id: replySummary
                    spacing: 8
                    Row {
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 4

                        Repeater {
                            model: Math.min(ThreadReplies.length, 5)
                            delegate: RoundedAvatar {
                                readonly property var person: ThreadReplies[index].user
                                width: 22
                                height: 22
                                radius: 4
                                name: person ? person.fullName || person.username : ""
                                visible: name.length > 0 || source.toString().length > 0
                                source: person && person.avatarUrl.toString() ? "image://emoji/slack/" + person.avatarUrl : ""
                            }
                        }
                    }

                    Label {
                        id: repliesCountLabel
                        anchors.verticalCenter: parent.verticalCenter
                        text: ThreadReplyCount === 1
                              ? qsTr("1 reply")
                              : qsTr("%1 replies").arg(ThreadReplyCount)
                        color: "#1d9bd1"
                        font.pixelSize: 13
                        font.weight: Font.Medium
                        font.underline: repliesMouse.containsMouse
                    }
                }

                Label {
                    id: lastReply
                    text: repliesBar.visible ? navigationState.lastReplyTime(model.ThreadLatestReplyTime, navigationState.currentTime) : ""
                    visible: text.length > 0
                    width: Math.min(implicitWidth, repliesRow.width)
                    elide: Text.ElideRight
                    font.pixelSize: 12
                    color: Theme.muted(palette)
                    topPadding: 2
                }
            }

            MouseArea {
                id: repliesMouse
                ToolTip.visible: containsMouse
                ToolTip.delay: 600
                ToolTip.text: lastReply.visible ? qsTr("Last reply: %1").arg(lastReply.text) : qsTr("View thread")
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    channelRoot.openReplies(itemDelegate.ListView.view.model,
                                            repliesBar.messagesIndex,
                                            repliesBar.messagesModel)
                }
            }
        }
    }

    onClicked: {
        if (selecting)
            return
        if (isSearchResult) {
            if (model.MessageChannelId && model.MessageChannelId.length > 0) {
                slackClient.openSearchResult(itemDelegate.messageWorkspaceId,
                                             model.MessageChannelId,
                                             model.SlackTimestamp,
                                             model.ThreadTs)
            } else if (model.Permalink !== "") {
                slackClient.openExternalUrl(model.Permalink)
            }
        } else if (model.Permalink !== "") {
            slackClient.openExternalUrl(model.Permalink)
        }
    }

    function handleLink(link) {
        if (link.indexOf("slaq://") === 0) {
            console.log("local link", link)
            if (link.indexOf("slaq://channel/") === 0) {
                var id = link.replace("slaq://channel/", "")
                slackClient.openChannelMention(itemDelegate.messageWorkspaceId, id)
            } else if (link.indexOf("slaq://usergroup/") === 0) {
                var groupId = link.replace("slaq://usergroup/", "")
                userGroupDrawer.showFor(itemDelegate.messageWorkspaceId, groupId)
            }
        } else {
            slackClient.openExternalUrl(link)
        }
    }
}
