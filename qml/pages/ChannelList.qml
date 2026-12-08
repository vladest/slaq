import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SortFilterProxyModel 0.2 as SFPM
import ".."
import "../components"

import com.iskrembilen 1.0

Page {
    id: channelsList

    property bool appActive: Qt.application.state === Qt.ApplicationActive

    spacing: 5
    property User selfUser: null
    title: teamRoot.teamName
    property var channelModel: SlackClient.chatsModel(teamRoot.teamId)
    onAppActiveChanged: {
        SlackClient.setAppActive(teamRoot.teamId, appActive)
    }

    Connections {
        target: SlackClient
        function onUsersModelChanged(teamId, usersModel) {
            if (teamId === teamRoot.teamId) {
                selfUser = SlackClient.selfUser(teamRoot.teamId)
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
                userDialog.teamId = teamRoot.teamId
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
                        SlackClient.cancelDnD(teamRoot.teamId)
                    }
                    SlackClient.setPresence(teamRoot.teamId, !(selfUser.presence == User.Away))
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
                    dndDialog.teamId = teamRoot.teamId
                    dndDialog.isDnd = (selfUser.presence == User.Dnd ? true : false)
                    dndDialog.open()
                }
            }
        }
    }

    header: RowLayout {
        spacing: Theme.paddingMedium
        ImageButton {
            id: button
            bgSizeW: Theme.headerSize + Theme.paddingMedium
            bgSizeH: Theme.headerSize + Theme.paddingMedium
            source: selfUser != null && selfUser.avatarUrl.toString().length > 0 ? "image://emoji/slack/" + selfUser.avatarUrl : ""
            onClicked: {
                userMenu.open()
            }
        }

        ColumnLayout {
            height: Theme.headerSize
            Layout.fillWidth: true
            RowLayout {
                spacing: Theme.paddingTiny
                Label {
                    Layout.fillWidth: true
                    text: channelsList.title
                    font.bold: true
                    height: Theme.headerSize
                }

                EmojiRoundButton {
                    text: "📂"
                    padding: 0
                    Layout.preferredWidth: 36
                    Layout.preferredHeight: 36
                    iconPixelSize: 20
                    radius: 18
                    ToolTip.visible: hovered
                    ToolTip.delay: 400
                    ToolTip.text: qsTr("Shared files")
                    onClicked: {
                        filesSharesList.open()
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Label {
                    text: selfUser != null ? selfUser.username: ""
                    font.bold: true
                    height: Theme.headerSize
                }
                UserStatusEmoji {
                    id: statusImage
                    user: selfUser
                    width: Theme.headerSize/2
                    height: Theme.headerSize/2
                }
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
            roleName: "IsOpen"
            value: true
        }
    }

    TextField {
        id: conversationFilter
        anchors.top: parent.top
        width: parent.width
        placeholderText: qsTr("Find a conversation…")
        Accessible.name: placeholderText
        Keys.onEscapePressed: clear()
    }

    ChannelListView {
        model: openChannelsProxy
        anchors.top: conversationFilter.bottom
        anchors.bottom: parent.bottom
        width: parent.width
    }
}
