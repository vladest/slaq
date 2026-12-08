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

    property var messageInput

    function editMessage() {
        if (model.User !== null && model.User.userId === teamRoot.slackClient.teamInfo().selfId) {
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
                SlackClient.addReaction(teamId, channel.id, model.SlackTimestamp,
                                        ImagesCache.getNameByEmoji(emoji));
            }
        }
    }

    Column {
        id: column
        height: implicitHeight
        width: parent.width - Theme.paddingLarge * (Screen.devicePixelRatio > 90 ? 4 : 2) - 20

        RowLayout {
            id: unreadSeparator
            visible: itemDelegate.showUnreadDivider
            width: itemDelegate.width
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
            spacing: Theme.paddingMedium
            leftPadding: sameuser && !(isReplies && model.ThreadIsParentMessage) ? Theme.avatarSize + Theme.paddingMedium : 0

            Image {
                id: avatarImage
                visible: !sameuser || (isReplies && model.ThreadIsParentMessage)
                height: visible ? Theme.avatarSize : 0
                sourceSize: visible ? Qt.size(Theme.avatarSize, Theme.avatarSize) : Qt.size(0, 0)
                source: visible && model.User !== null && model.User.avatarUrl.toString().length > 0
                        ? "image://emoji/slack/" + model.User.avatarUrl
                        : ""
            }

            Column {
                id: columnText
                height: implicitHeight
                width: parent.width
                spacing: 1

                Control {
                    topPadding: Theme.paddingLarge
                    width: parent.width - avatarImage.width - parent.spacing
                    height: contentLabel.text.length == 0 ? topPadding : contentLabel.implicitHeight + topPadding
                    RowLayout {
                        spacing: Theme.paddingMedium/2
                        visible: !sameuser || itemDelegate.containsMouse
                        height: visible ? Theme.paddingLarge : 0
                        anchors.top: parent.top
                        anchors.topMargin: 2

                        Label {
                            id: nameLabel
                            visible: !sameuser
                            text: User != null ? User.fullName.length > 0 ? User.fullName : (User.username !== "" ? User.username : "Private") : "Undefined"
                            font.pixelSize: Theme.fontSizeMedium
                            font.bold: true
                            font.italic: false
                        }

                        Label {
                            id: nickLabel
                            visible: !sameuser
                            text: "(@" + (User != null ? (User.username !== "" ? User.username : "Private") : "Undefined" ) + ")"
                            font.pixelSize: Theme.fontSizeMedium
                            font.italic: false
                            MouseArea {
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (User != null) {
                                        messageInput.insertMention(User.username)
                                    }
                                }
                            }
                        }

                        UserStatusEmoji {
                            width: 16
                            height: 16
                            user: User
                            visible: User != null && User.statusEmoji.length > 0 && !sameuser
                        }

                        Label {
                            text: Qt.formatDateTime(model.Time, "yyyy/MM/dd H:mm:ss")
                            font.italic: false
                            font.pixelSize: Theme.fontSizeMedium
                            height: nickLabel.height
                            verticalAlignment: Text.AlignVCenter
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
                                         (model.User != null && model.User.userId === teamRoot.slackClient.teamInfo().selfId)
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
                                                             model.User.userId === teamRoot.slackClient.teamInfo().selfId)
                                text: input.updating ? "✖" : "✎" //"💾"
                                font.pixelSize: Theme.fontSizeLarge
                                onClicked: {
                                    editMessage()
                                }
                                background: Item {}
                            }
                        }
                    }

                    SlaqTextTooltips {
                        id: contentLabel
                        y: parent.topPadding
                        color: window.palette.text
                        linkColor: contentLabel.palette.link
                        width: parent.width
                        font.pixelSize: Theme.fontSizeLarge
                        font.italic: model.IsChanged
                        font.underline: model.Subtype === "me_message"
                        verticalAlignment: Text.AlignVCenter
                        chat: channelsList.channelModel
                        text: model.Text
                        wrapMode: Text.Wrap
                        selectByMouse: true
                        itemFocusOnUnselect: messageInput
                    }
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
            leftPadding: Theme.avatarSize + Theme.paddingMedium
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
            leftPadding: Theme.avatarSize + Theme.paddingMedium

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
                    onClicked: SlackClient.openExternalUrl(modelData)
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
                width: active ? Math.min(480, Math.max(240, column.width - Theme.avatarSize - Theme.paddingMedium)) : 0
                height: active ? Math.round(width * 9 / 16) : 0
                sourceComponent: YoutubePreviewCard {
                    youtubeId: bareYoutubeLoader.bareVideoId
                    activeChannel: (typeof teamRoot === "undefined" || typeof channel === "undefined")
                                   ? true
                                   : (teamRoot != null && channel != null
                                      && typeof teamsSwipe !== "undefined" && teamsSwipe != null
                                      && teamsSwipe.currentItem != null && teamsSwipe.currentItem.item != null
                                      && teamRoot.currentChannelId === channel.id
                                      && teamId === teamsSwipe.currentItem.item.teamId)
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
            width: parent.width - Theme.avatarSize - Theme.paddingMedium
            x: Theme.avatarSize + Theme.paddingMedium
            spacing: 6

            Repeater {
                id: reactionsRepeater
                model: Reactions

                Reaction {
                    reaction: Reactions[index]
                    selfUserId: teamRoot.slackClient.teamInfo().selfId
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
            x: Theme.avatarSize + Theme.paddingMedium
            width: Math.min(parent.width - Theme.avatarSize - Theme.paddingMedium,
                            Math.max(repliesRow.implicitWidth + 16, 220))
            height: visible ? 32 : 0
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

            Row {
                id: repliesRow
                anchors.verticalCenter: parent.verticalCenter
                anchors.left: parent.left
                anchors.leftMargin: 4
                spacing: 6

                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 4

                    Repeater {
                        model: Math.min(ThreadReplies.length, 5)
                        delegate: Rectangle {
                            readonly property var replyObj: ThreadReplies[index]
                            readonly property string avatarPath: (replyObj != null && replyObj.user != null && replyObj.user.avatarUrl !== "")
                                                                 ? ("image://emoji/slack/" + replyObj.user.avatarUrl) : ""
                            width: 24
                            height: 24
                            radius: 5
                            clip: true
                            color: Qt.rgba(window.palette.windowText.r, window.palette.windowText.g, window.palette.windowText.b, 0.12)
                            visible: avatarPath.length > 0

                            Image {
                                anchors.fill: parent
                                source: parent.avatarPath
                                sourceSize: Qt.size(24, 24)
                                fillMode: Image.PreserveAspectCrop
                                smooth: true
                            }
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
                    font.weight: Font.DemiBold
                    font.underline: repliesMouse.containsMouse
                }

                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("View thread ›")
                    font.pixelSize: 12
                    opacity: repliesMouse.containsMouse ? 0.65 : 0.0
                    Behavior on opacity { NumberAnimation { duration: 100 } }
                }
            }

            MouseArea {
                id: repliesMouse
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
            SlackClient.openExternalUrl(model.Permalink)
        }
    }

    function handleLink(link) {
        if (link.indexOf("slaq://") === 0) {
            console.log("local link", link)
            if (link.indexOf("slaq://channel") === 0) {
                var id = link.replace("slaq://channel/", "")
                SlackClient.joinChannel(teamRoot.teamId, id)
            }
        } else {
            SlackClient.openExternalUrl(link)
        }
    }
}
