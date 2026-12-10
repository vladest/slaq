import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

import ".."
import "../components"

import com.iskrembilen 1.0

ListView {
    id: listView

    required property bool searching
    property double nowSeconds: Date.now() / 1000
    readonly property double cutoff: settings.sidebarInactivityDays > 0 && !searching
                                     ? nowSeconds - settings.sidebarInactivityDays * 86400 : 0
    property var expandedSections: ({})
    property var inactiveCounts: ({})

    function isInactive(seconds) {
        return seconds > 0 && seconds < cutoff
    }

    function updateCounts() {
        const counts = {}
        if (model && cutoff > 0) {
            for (let i = 0; i < model.count; ++i) {
                if (isInactive(model.get(i, "LastActivitySeconds"))) {
                    const section = model.get(i, "Section")
                    counts[section] = (counts[section] || 0) + 1
                }
            }
        }
        inactiveCounts = counts
    }

    function scheduleCounts() { Qt.callLater(updateCounts) }
    onCutoffChanged: scheduleCounts()
    onModelChanged: scheduleCounts()
    Component.onCompleted: scheduleCounts()
    Connections {
        target: listView.model
        function onDataChanged() { listView.scheduleCounts() }
        function onCountChanged() { listView.scheduleCounts() }
        function onModelReset() { listView.scheduleCounts() }
    }
    Timer {
        interval: 60000
        running: listView.visible && settings.sidebarInactivityDays > 0
        repeat: true
        onTriggered: listView.nowSeconds = Date.now() / 1000
    }
    onVisibleChanged: if (visible) nowSeconds = Date.now() / 1000

    ScrollBar.vertical: ModernScrollBar { }

    function setIndex(ind) {
        currentIndex = ind
    }
    interactive: true
    clip: true

    function leave(chatType, channelId, channelName) {
        switch (chatType) {
        case ChatsModel.Channel:
            slackClient.leaveChannel(teamRoot.workspaceId, channelId)
            break

        case ChatsModel.Group:
        case ChatsModel.MultiUserConversation:
        case ChatsModel.Conversation:
            leaveDialog.name = channelName
            leaveDialog.channelId = channelId
            leaveDialog.teamId = teamRoot.workspaceId
            leaveDialog.open()
            break
        }
    }

    function archive(chatType, channelId, channelName) {
        switch (chatType) {
        case ChatsModel.Channel:
            archiveDialog.name = channelName
            archiveDialog.channelId = channelId
            archiveDialog.teamId = teamRoot.workspaceId
            archiveDialog.open()
            break
        }
    }
    section {
        property: "Section"
        criteria: ViewSection.FullString
        delegate: Label {
            width: listView.width
            id: sectionLabel
            readonly property int inactiveCount: listView.inactiveCounts[section] || 0
            readonly property bool expanded: !!listView.expandedSections[section]
            leftPadding: disclosure.visible ? disclosure.width : Theme.paddingMedium
            text: section
            padding: Theme.paddingMedium
            background: Item {
                width: listView.width

                ToolButton {
                    id: disclosure
                    visible: sectionLabel.inactiveCount > 0
                    width: 30
                    height: parent.height
                    Accessible.name: (sectionLabel.expanded
                                      ? qsTr("Hide inactive conversations in %1 (%2)")
                                      : qsTr("Show inactive conversations in %1 (%2)"))
                                     .arg(section).arg(sectionLabel.inactiveCount)
                    ToolTip.visible: hovered
                    ToolTip.text: Accessible.name
                    contentItem: Label {
                        text: "›"
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        rotation: sectionLabel.expanded ? 90 : 0
                        Behavior on rotation { NumberAnimation { duration: 120 } }
                    }
                    onClicked: {
                        const expanded = Object.assign({}, listView.expandedSections)
                        expanded[section] = !sectionLabel.expanded
                        listView.expandedSections = expanded
                    }
                }
                EmojiRoundButton {
                    visible: section === qsTr("Channels") || section === qsTr("Direct messages")
                             || section === qsTr("Group direct messages")
                    width: parent.height / 1.1
                    height: parent.height / 1.1
                    padding: 0
                    iconPixelSize: 18
                    flat: true
                    Material.elevation: 0
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.right: parent.right
                    anchors.rightMargin: listView.ScrollBar.vertical.width + Theme.paddingSmall
                    text: "+"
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
            var channel = slackClient.getChannel(teamRoot.workspaceId, channelId);
            console.warn("got channel", channel.name)
            pageStack.loadChannel(channel)
        }
    }

    delegate: Loader {
        width: listView.width
        active: !listView.isInactive(model.LastActivitySeconds) || !!listView.expandedSections[model.Section]
        visible: active
        height: active ? 30 : 0
        sourceComponent: SwipeDelegate {
            id: delegate
            text: model.Name
            hoverEnabled: true
            highlighted: navigationState.teamId === teamRoot.workspaceId && navigationState.currentChannelId === model.Id
            readonly property bool hasUnread: model.HasUnreads || model.UnreadCountDisplay > 0 || model.UnreadCount > 0 || model.UnreadCountPersonal > 0
            readonly property int badgeCount: model.Type === ChatsModel.Conversation
                                              ? Math.max(model.UnreadCountDisplay, model.UnreadCountPersonal, model.UnreadCount)
                                              : model.UnreadCountPersonal
            height: 30
            padding: 0
            leftPadding: 8
            rightPadding: 8
            background: Rectangle {
                radius: 6
                color: delegate.highlighted || delegate.hovered ? Theme.selected(window.palette) : "transparent"
            }
            ProfileHoverHandler {
                user: model.Type === ChatsModel.Conversation && !delegate.swipe.position && !actionsMenu.visible
                      ? model.DirectUser : null
            }
            swipe.enabled: true
            contentItem: RowLayout {
                spacing: 8
                SidebarIcon {
                    visible: model.Type !== ChatsModel.Conversation
                    Layout.preferredWidth: 14
                    Layout.preferredHeight: 14
                    symbol: model.Type === ChatsModel.MultiUserConversation ? "members" : model.IsPrivate ? "lock" : "hash"
                    stroke: delegate.highlighted || delegate.hasUnread ? Theme.primary(window.palette) : Theme.secondary(window.palette)
                }
                Item {
                    visible: model.Type === ChatsModel.Conversation
                    Layout.preferredWidth: 22
                    Layout.preferredHeight: 22
                    RoundedAvatar {
                        anchors.fill: parent
                        radius: 5
                        name: model.Name || model.Id
                        source: model.DirectUser && model.DirectUser.avatarUrl.toString()
                                ? "image://emoji/slack/" + model.DirectUser.avatarUrl : ""
                    }
                    Rectangle {
                        readonly property int presence: model.DirectUser ? model.DirectUser.presence : User.Unknown
                        visible: model.Section !== qsTr("Apps") &&
                                 (presence === User.Active || presence === User.Away || presence === User.Dnd)
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        width: 9
                        height: 9
                        radius: width / 2
                        border.width: 1
                        border.color: window.palette.window
                        color: presence === User.Active ? "#2bac76" : presence === User.Dnd ? "#d95865" : Theme.secondary(window.palette)
                        Rectangle {
                            anchors.centerIn: parent
                            visible: parent.presence !== User.Active
                            width: 5
                            height: parent.presence === User.Away ? 5 : 1
                            radius: height / 2
                            color: window.palette.window
                        }
                    }
                }

                Label {
                    text: model.Name
                    elide: Text.ElideRight
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                    font.pixelSize: 13
                    font.weight: delegate.hasUnread ? Font.DemiBold : Font.Normal
                    color: delegate.hasUnread || delegate.highlighted ? Theme.primary(palette) : Theme.muted(palette)
                }

                UserStatusEmoji {
                    user: model.DirectUser
                    visible: !!user && user.statusEmoji.length > 0
                    Layout.preferredWidth: 16
                    Layout.preferredHeight: 16
                }
                Item { Layout.fillWidth: true }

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
                if (model.Id === navigationState.currentChannelId) {
                    console.warn("Clicked on same channel")
                    return
                }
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
                    onTriggered: slackClient.setConversationStar(teamRoot.workspaceId, model.Id, !model.IsStarred)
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
}
