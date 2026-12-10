import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SortFilterProxyModel 0.2 as SFPM
import ".."
import "../components"

import com.iskrembilen 1.0

Page {
    id: channelsList


    spacing: 5
    property User selfUser: null
    title: teamRoot.title
    property var channelModel: slackClient.chatsModel(teamRoot.workspaceId)
    Connections {
        target: slackClient
        function onUsersModelChanged(teamId, usersModel) {
            if (teamId === teamRoot.workspaceId) {
                selfUser = slackClient.selfUser(teamRoot.workspaceId)
                console.log("got user", selfUser)
            }
        }
    }

    Menu {
        id: userMenu
        Action {
            text: qsTr("Photo/Status")
            onTriggered: {
                userDialog.user = selfUser
                userDialog.teamId = teamRoot.workspaceId
                userDialog.open()
            }
        }
        Menu {
            title: qsTr("Presence")
            MenuItem {
                text: qsTr("Away")
                checked: selfUser != null && selfUser.presence == User.Away
                checkable: true
                icon.source: "qrc:/icons/away-icon.png"
                icon.color: "transparent"
                onTriggered: {
                    if (selfUser.presence == User.Dnd) {
                        slackClient.cancelDnD(teamRoot.workspaceId)
                    }
                    slackClient.setPresence(teamRoot.workspaceId, !(selfUser.presence == User.Away))
                }
            }
            MenuItem {
                text: qsTr("DnD")
                checkable: true
                checked: selfUser != null ? selfUser.presence === User.Dnd : false
                icon.source: "qrc:/icons/dnd-icon.png"
                icon.color: "transparent"
                onTriggered: {
                    dndDialog.user = selfUser
                    dndDialog.teamId = teamRoot.workspaceId
                    dndDialog.isDnd = (selfUser.presence == User.Dnd ? true : false)
                    dndDialog.open()
                }
            }
        }
    }

    header: Item {
        implicitHeight: 50
        RowLayout {
            anchors.fill: parent
            anchors.margins: 8
            spacing: 8
            ToolButton {
                padding: 0
                Layout.preferredWidth: 32
                Layout.preferredHeight: 32
                Accessible.name: qsTr("User menu")
                contentItem: RoundedAvatar {
                    name: selfUser ? selfUser.fullName || selfUser.username : ""
                    source: selfUser && selfUser.avatarUrl.toString() ? "image://emoji/slack/" + selfUser.avatarUrl : ""
                }
                onClicked: userMenu.open()
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Label { Layout.fillWidth: true; text: channelsList.title; elide: Text.ElideRight; font.pixelSize: 14; font.bold: true }
                RowLayout {
                    spacing: 4
                    Label { text: selfUser ? selfUser.username : ""; font.pixelSize: 12; color: Theme.muted(palette) }
                    UserStatusEmoji { Layout.preferredWidth: 14; Layout.preferredHeight: 14; user: selfUser }
                }
            }
            ToolButton {
                Layout.preferredWidth: 28
                Layout.preferredHeight: 28
                text: "+"
                Accessible.name: qsTr("New direct message")
                ToolTip.visible: hovered
                ToolTip.text: Accessible.name
                onClicked: {
                    teamRoot.chatSelect.state = "users"
                    teamRoot.chatSelect.open()
                }
            }
            ToolButton {
                Layout.preferredWidth: 28
                Layout.preferredHeight: 28
                Accessible.name: qsTr("Shared files")
                ToolTip.visible: hovered
                ToolTip.text: Accessible.name
                contentItem: Item { SidebarIcon { anchors.centerIn: parent; symbol: "folder"; stroke: Theme.muted(window.palette) } }
                onClicked: filesSharesList.open()
            }
        }
    }

    SFPM.SortFilterProxyModel {
        id: openChannelsProxy
        filterRoleName: "Name"
        filterPatternSyntax: SFPM.SortFilterProxyModel.FixedString
        filterCaseSensitivity: Qt.CaseInsensitive
        filterPattern: conversationFilter.text.trim().replace(/^#/, "")
        sourceModel: channelModel
        filters: SFPM.ValueFilter {
            roleName: "SidebarVisible"
            value: true
        }
    }

    TextField {
        id: conversationFilter
        anchors.top: parent.top
        x: 8
        width: parent.width - 16
        height: 32
        leftPadding: 32
        rightPadding: 10
        verticalAlignment: TextInput.AlignVCenter
        topPadding: 0
        bottomPadding: 0
        background: Rectangle {
            radius: 6
            color: "transparent"
            border.color: conversationFilter.activeFocus ? window.palette.highlight : Theme.divider(window.palette)
            SidebarIcon { x: 10; anchors.verticalCenter: parent.verticalCenter; width: 14; height: 14; symbol: "search"; stroke: Theme.muted(window.palette) }
        }
        placeholderText: qsTr("Find a conversation…")
        Accessible.name: placeholderText
        Keys.onEscapePressed: clear()
    }

    HuddlesSection {
        id: huddlesSection
        anchors.top: conversationFilter.bottom
        x: 8
        width: parent.width - 16
        teamId: teamRoot.workspaceId
        chats: channelsList.channelModel
    }

    ChannelListView {
        model: openChannelsProxy
        searching: openChannelsProxy.filterPattern.length > 0
        anchors.top: huddlesSection.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 8
        anchors.rightMargin: 8
    }
}
