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

    UserProfileMenu {
        id: userMenu
        parent: Overlay.overlay
        teamId: teamRoot.workspaceId
        teamName: channelsList.title
        user: channelsList.selfUser
        onProfileRequested: {
            userDialog.openFor(teamRoot.workspaceId, channelsList.selfUser)
        }
        onPreferencesRequested: {
            profilePreferencesDialog.openFor(teamRoot.workspaceId, channelsList.title, channelsList.selfUser, 1)
        }
        onNotificationsRequested: {
            dndDialog.user = channelsList.selfUser
            dndDialog.teamId = teamRoot.workspaceId
            dndDialog.isDnd = (channelsList.selfUser !== null && channelsList.selfUser.presence === User.Dnd)
            dndDialog.open()
        }
        onSignOutRequested: {
            signOutDialog.open()
        }
    }

    Dialog {
        id: signOutDialog
        anchors.centerIn: Overlay.overlay
        parent: Overlay.overlay
        modal: true
        title: qsTr("Sign out")
        standardButtons: Dialog.Yes | Dialog.Cancel
        Label {
            text: qsTr("Sign out of %1?").arg(channelsList.title)
            wrapMode: Text.Wrap
        }
        onAccepted: slackClient.leaveTeam(teamRoot.workspaceId)
    }

    header: Item {
        implicitHeight: 50
        RowLayout {
            anchors.fill: parent
            anchors.margins: 8
            spacing: 8
            ToolButton {
                id: avatarButton
                padding: 0
                Layout.preferredWidth: 32
                Layout.preferredHeight: 32
                Accessible.name: qsTr("User menu")
                contentItem: UserPresenceAvatar {
                    radius: 6
                    user: channelsList.selfUser
                }
                onClicked: {
                    if (userMenu.opened) {
                        userMenu.close()
                    } else {
                        const pt = avatarButton.mapToItem(Overlay.overlay, 0, avatarButton.height + 6)
                        userMenu.x = Math.max(8, Math.min(window.width - userMenu.width - 8, pt.x))
                        userMenu.y = Math.max(8, Math.min(window.height - userMenu.height - 8, pt.y))
                        userMenu.open()
                    }
                }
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
        filters: [
            SFPM.ValueFilter {
                roleName: "SidebarVisible"
                value: true
            },
            SFPM.ValueFilter {
                enabled: settings.sidebarFilterMode === 2 && conversationFilter.text.trim().length === 0
                roleName: "HasUnreads"
                value: true
            },
            SFPM.ValueFilter {
                enabled: !settings.showSidebarStarred
                inverted: true
                roleName: "Section"
                value: qsTr("Starred")
            },
            SFPM.ValueFilter {
                enabled: !settings.showSidebarApps
                inverted: true
                roleName: "Section"
                value: qsTr("Apps")
            }
        ]
    }

    SearchInput {
        id: conversationFilter
        anchors.top: parent.top
        x: 8
        width: parent.width - 16
        placeholderText: qsTr("Find a conversation…")
    }

    HuddlesSection {
        id: huddlesSection
        visible: settings.showSidebarHuddles
        anchors.top: conversationFilter.bottom
        x: 8
        width: parent.width - 16
        height: visible ? implicitHeight : 0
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
