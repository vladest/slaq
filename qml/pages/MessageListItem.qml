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
    property bool isSearchResult: false
    property bool isReplies: false
    property bool emojiSelectorCalled: false

    property var messagesModel: model
    property int firstUnreadIndex: -1
    readonly property bool showUnreadDivider: !isSearchResult && !isReplies
                                              && firstUnreadIndex >= 0
                                              && index === firstUnreadIndex
    // counts as same if previous user is same and last message was within 3 minutes
    readonly property bool sameuser: !showUnreadDivider && model.SameUser && model.TimeDiff < 180000

    readonly property int textIndent: 48
    property var messageInput

    function editMessage() {
        if (model.User !== null && model.User.userId === teamRoot.teamClient.teamInfo().selfId) {
            if (messageInput.updating === true) {
                messageInput.updating = false
                messageInput.loadForEdit("")
            } else {
                messageInput.updating = true
                messageInput.messageTime = model.Time
                messageInput.messageSlackTime = model.SlackTimestamp
                messageInput.loadForEdit(model.OriginalText)
            }
        }
    }

    Connections {
        target: emojiSelector
        enabled: itemDelegate.emojiSelectorCalled
        function onEmojiSelected(emoji) {
            emojiSelectorCalled = false
            if (emojiSelector.state === "reaction" && emoji !== "") {
                slackClient.addReaction(teamRoot.workspaceId, channel.id, model.SlackTimestamp,
                                        imagesCache.getNameByEmoji(emoji));
            }
        }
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
            topPadding: sameuser ? 0 : 10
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
                    implicitHeight: headerRow.visible ? Math.max(20, headerRow.implicitHeight) : 0
                    height: implicitHeight
                    RowLayout {
                        id: headerRow
                        width: parent.width
                        spacing: 8
                        visible: !sameuser || itemDelegate.containsMouse
                        Label {
                            id: nameLabel
                            visible: !sameuser
                            Layout.maximumWidth: Math.max(48, headerRow.width - 85)
                            elide: Text.ElideRight
                            text: model.User ? model.User.fullName || model.User.username : qsTr("Unknown user")
                            font.pixelSize: 15
                            font.bold: true
                            color: Theme.primary(palette)
                            ProfileHoverHandler { user: model.User }
                            TapHandler { onTapped: if (model.User) messageInput.insertMention(model.User.username) }
                        }
                        Label {
                            text: Qt.formatTime(model.Time, "HH:mm")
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
                            visible: !!model.User && model.User.statusEmoji.length > 0 && !sameuser
                        }
                        Label {
                            id: channelLabel
                            enabled: isSearchResult
                            visible: isSearchResult
                            text: "#"+model.ChannelName
                            font.pixelSize: Theme.fontSizeLarge
                            font.bold: true
                            font.italic: false
                        }
                        Row {
                            visible: itemDelegate.containsMouse
                            spacing: Theme.paddingMedium/2
                            EmojiRoundButton {
                                id: emojiButton
                                padding: 0
                                visible: !isSearchResult
                                text: "😎"
                                font.pixelSize: Theme.fontSizeLarge
                                onClicked: {
                                    emojiSelector.x = mapToItem(teamsSwipe, x, y).x
                                    emojiSelector.y = mapToItem(teamsSwipe, x, y).y - emojiSelector.height
                                    emojiSelector.state = "reaction"
                                    itemDelegate.emojiSelectorCalled = true
                                    emojiSelector.open()
                                }
                                background: Item {}
                            }
                            EmojiRoundButton {
                                id: startThreadButton
                                padding: 0
                                visible: !isSearchResult && !itemDelegate.ListView.view.model.isThreadModel()
                                text: "\uD83D\uDCAC"
                                font.pixelSize: Theme.fontSizeLarge
                                onClicked: {
                                    channelRoot.openReplies(itemDelegate.ListView.view.model, index, model)
                                }
                                background: Item {}
                            }
                            EmojiRoundButton {
                                id: trashButton
                                padding: 0
                                visible: !isSearchResult &&
                                         (model.User != null && model.User.userId === teamRoot.teamClient.teamInfo().selfId)
                                text: "\uD83D\uDDD1"
                                font.pixelSize: Theme.fontSizeLarge
                                onClicked: {
                                    teamRoot.deleteMessage(channel.id, model.SlackTimestamp)
                                }
                                background: Item {}
                            }
                            EmojiRoundButton {
                                padding: 0
                                id: editButton
                                visible: !isSearchResult && (model.User != null &&
                                                             model.User.userId === teamRoot.teamClient.teamInfo().selfId)
                                text: input.updating ? "✖" : "✎" //"💾"
                                font.pixelSize: Theme.fontSizeLarge
                                onClicked: {
                                    editMessage()
                                }
                                background: Item {}
                            }
                        }
                        Item { Layout.fillWidth: true }
                    }
                }
                MessageBody {
                    id: contentLabel
                    width: parent.width
                    message: model.Text
                    chatModel: channelsList.channelModel
                    focusTarget: messageInput
                    edited: model.IsChanged
                    action: model.Subtype === "me_message"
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

            Repeater {
                id: attachmentRepeater
                model: Attachments

                delegate: Attachment {
                    width: column.width
                    //Layout.maximumWidth: column.width
                    attachment: Attachments[index]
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

                onClicked: {
                    emojiSelector.x = mapToItem(teamsSwipe, 0, 0).x
                    emojiSelector.y = mapToItem(teamsSwipe, 0, 0).y - emojiSelector.height
                    emojiSelector.state = "reaction"
                    itemDelegate.emojiSelectorCalled = true
                    emojiSelector.open()
                }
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
        if (model.Permalink !== "") {
            slackClient.openExternalUrl(model.Permalink)
        }
    }

    function handleLink(link) {
        if (link.indexOf("slaq://") === 0) {
            console.log("local link", link)
            if (link.indexOf("slaq://channel") === 0) {
                var id = link.replace("slaq://channel/", "")
                slackClient.joinChannel(teamRoot.workspaceId, id)
            }
        } else {
            slackClient.openExternalUrl(link)
        }
    }
}
