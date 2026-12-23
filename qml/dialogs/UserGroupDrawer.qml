import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.iskrembilen 1.0
import ".."
import "../components"

PanelDrawer {
    id: drawer

    y: Theme.paddingMedium
    bottomMargin: Theme.paddingMedium

    edge: Qt.RightEdge
    width: Math.min(480, Math.max(320, 0.36 * window.width))
    height: window.height - Theme.paddingMedium

    property string teamId: ""
    property string userGroupId: ""
    property var groupDetails: ({})
    property bool loading: false
    property string memberFilter: ""

    readonly property var currentChatsModel: teamId.length > 0 ? slackClient.chatsModel(teamId) : null
    readonly property var currentUsersModel: teamId.length > 0 ? slackClient.usersModel(teamId) : null
    readonly property var allMembers: groupDetails.members || []
    readonly property var allChannels: groupDetails.channels || []
    readonly property var filteredMembers: {
        const needle = memberFilter.trim().toLowerCase()
        if (!needle.length) {
            return allMembers
        }
        const out = []
        for (let i = 0; i < allMembers.length; ++i) {
            const m = allMembers[i]
            const hay = ((m.displayName || "") + " " + (m.username || "") + " " + (m.title || "")).toLowerCase()
            if (hay.indexOf(needle) !== -1) {
                out.push(m)
            }
        }
        return out
    }

    function refresh() {
        if (!teamId.length || !userGroupId.length) {
            return
        }
        groupDetails = slackClient.userGroupDetails(teamId, userGroupId) || ({})
    }

    function showFor(workspaceId, groupId) {
        if (!workspaceId || !groupId) {
            return
        }
        teamId = workspaceId
        userGroupId = groupId
        memberFilter = ""
        loading = true
        refresh()
        slackClient.requestUserGroupDetails(workspaceId, groupId)
        open()
    }

    Timer {
        id: refreshThrottle
        interval: 120
        repeat: false
        onTriggered: drawer.refresh()
    }

    Connections {
        target: drawer.currentChatsModel
        enabled: drawer.opened && !!drawer.currentChatsModel
        function onUserGroupsChanged() {
            refreshThrottle.restart()
        }
        function onRowsInserted() {
            refreshThrottle.restart()
        }
    }

    Connections {
        target: drawer.currentUsersModel
        enabled: drawer.opened && !!drawer.currentUsersModel
        function onDataChanged() {
            refreshThrottle.restart()
        }
    }

    Connections {
        target: slackClient
        function onUserGroupDetailsLoaded(tId, gId) {
            if (tId === drawer.teamId && gId === drawer.userGroupId) {
                drawer.loading = false
                drawer.refresh()
            }
        }
        function onChannelOpenRequested(tId, channel) {
            if (drawer.opened) {
                drawer.close()
            }
        }
    }

    Connections {
        target: navigationState
        function onTeamChanged() {
            if (drawer.opened) {
                drawer.close()
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.paddingMedium
        spacing: Theme.paddingSmall

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Rectangle {
                Layout.preferredWidth: 38
                Layout.preferredHeight: 38
                radius: 8
                color: Qt.alpha(drawer.palette.highlight, 0.16)
                border.width: 1
                border.color: Qt.alpha(drawer.palette.highlight, 0.32)

                SidebarIcon {
                    anchors.centerIn: parent
                    width: 20
                    height: 20
                    symbol: "members"
                    stroke: drawer.palette.highlight
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Label {
                        Layout.fillWidth: true
                        font.bold: true
                        font.pixelSize: Theme.fontSizeLarge
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: drawer.groupDetails.name || drawer.userGroupId
                    }

                    Rectangle {
                        visible: !!drawer.groupDetails.disabled
                        radius: 4
                        color: Qt.alpha("#e01e5a", 0.16)
                        implicitWidth: disabledLbl.implicitWidth + 10
                        implicitHeight: disabledLbl.implicitHeight + 4
                        Label {
                            id: disabledLbl
                            anchors.centerIn: parent
                            text: qsTr("Disabled")
                            font.pixelSize: 10
                            font.weight: Font.DemiBold
                            color: "#e01e5a"
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    font.pixelSize: 12
                    color: Theme.muted(drawer.palette)
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    text: drawer.groupDetails.handle ? ("@" + drawer.groupDetails.handle) : ""
                }
            }

            BusyIndicator {
                Layout.preferredWidth: 22
                Layout.preferredHeight: 22
                visible: drawer.loading
                running: drawer.loading && drawer.opened
            }

            ToolButton {
                text: "✕"
                font.pixelSize: 16
                focusPolicy: Qt.NoFocus
                Accessible.name: qsTr("Close")
                onClicked: drawer.close()
            }
        }

        Label {
            Layout.fillWidth: true
            visible: text.length > 0
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            font.pixelSize: 13
            color: Theme.secondary(drawer.palette)
            text: drawer.groupDetails.description || ""
        }

        Label {
            Layout.fillWidth: true
            font.pixelSize: 12
            color: Theme.muted(drawer.palette)
            text: {
                const mCount = drawer.allMembers.length || drawer.groupDetails.userCount || 0
                const cCount = drawer.allChannels.length
                return qsTr("%1 members · %2 channels").arg(mCount).arg(cCount)
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.divider(drawer.palette)
        }

        ScrollView {
            id: bodyScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth
            ScrollBar.vertical: ModernScrollBar {}

            ColumnLayout {
                width: bodyScroll.availableWidth
                spacing: 14

                // Associated channels section
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Label {
                            text: qsTr("Associated channels")
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            color: Theme.muted(drawer.palette)
                        }

                        Label {
                            text: String(drawer.allChannels.length)
                            font.pixelSize: 11
                            color: Theme.muted(drawer.palette)
                        }

                        Item { Layout.fillWidth: true }
                    }

                    Label {
                        visible: drawer.allChannels.length === 0 && !drawer.loading
                        text: qsTr("No associated channels")
                        font.pixelSize: 13
                        color: Theme.muted(drawer.palette)
                        leftPadding: 4
                    }

                    Repeater {
                        model: drawer.allChannels
                        delegate: Rectangle {
                            id: channelRow
                            required property var modelData
                            Layout.fillWidth: true
                            implicitHeight: channelContent.implicitHeight + 12
                            radius: 6
                            color: channelHover.hovered
                                   ? Theme.cardSurfaceHover(drawer.palette)
                                   : Theme.cardSurface(drawer.palette)
                            border.width: 1
                            border.color: channelHover.hovered
                                          ? Theme.cardBorderHover(drawer.palette)
                                          : Theme.cardBorder(drawer.palette)

                            HoverHandler { id: channelHover }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (drawer.teamId !== navigationState.teamId) {
                                        window.activateWorkspaceForJump(drawer.teamId, null, "", "")
                                    }
                                    slackClient.openChannelMention(drawer.teamId, channelRow.modelData.id)
                                    drawer.close()
                                }
                            }

                            RowLayout {
                                id: channelContent
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 8

                                SidebarIcon {
                                    Layout.preferredWidth: 15
                                    Layout.preferredHeight: 15
                                    symbol: channelRow.modelData.isPrivate ? "lock" : "hash"
                                    stroke: Theme.muted(drawer.palette)
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1

                                    Label {
                                        Layout.fillWidth: true
                                        text: channelRow.modelData.name || channelRow.modelData.id
                                        textFormat: Text.PlainText
                                        elide: Text.ElideRight
                                        font.pixelSize: 14
                                        font.weight: Font.Medium
                                        color: Theme.primary(drawer.palette)
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        visible: text.length > 0
                                        text: channelRow.modelData.purpose || ""
                                        textFormat: Text.PlainText
                                        elide: Text.ElideRight
                                        font.pixelSize: 12
                                        color: Theme.muted(drawer.palette)
                                    }
                                }

                                Label {
                                    visible: (channelRow.modelData.memberCount || -1) >= 0
                                    text: qsTr("%1").arg(channelRow.modelData.memberCount)
                                    font.pixelSize: 12
                                    color: Theme.muted(drawer.palette)
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: Theme.divider(drawer.palette)
                }

                // Members section
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Label {
                            text: qsTr("Members")
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            color: Theme.muted(drawer.palette)
                        }

                        Label {
                            text: String(drawer.allMembers.length)
                            font.pixelSize: 11
                            color: Theme.muted(drawer.palette)
                        }

                        Item { Layout.fillWidth: true }
                    }

                    TextField {
                        id: memberSearchField
                        Layout.fillWidth: true
                        visible: drawer.allMembers.length > 6
                        placeholderText: qsTr("Filter members…")
                        text: drawer.memberFilter
                        font.pixelSize: 13
                        onTextChanged: drawer.memberFilter = text
                    }

                    Label {
                        visible: drawer.filteredMembers.length === 0 && !drawer.loading
                        text: drawer.allMembers.length === 0
                              ? qsTr("No members")
                              : qsTr("No matching members")
                        font.pixelSize: 13
                        color: Theme.muted(drawer.palette)
                        leftPadding: 4
                    }

                    Repeater {
                        model: drawer.filteredMembers
                        delegate: Rectangle {
                            id: memberRow
                            required property var modelData
                            Layout.fillWidth: true
                            implicitHeight: memberContent.implicitHeight + 12
                            radius: 6
                            color: memberHover.hovered
                                   ? Theme.cardSurfaceHover(drawer.palette)
                                   : "transparent"

                            HoverHandler { id: memberHover }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: memberRow.modelData.user ? Qt.PointingHandCursor : Qt.ArrowCursor
                                onClicked: function(mouse) {
                                    if (memberRow.modelData.user) {
                                        mentionProfileCard.showFor(memberRow, memberRow.modelData.user, mouse.x, mouse.y)
                                    }
                                }
                            }

                            RowLayout {
                                id: memberContent
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.leftMargin: 8
                                anchors.rightMargin: 8
                                spacing: 10

                                UserPresenceAvatar {
                                    Layout.preferredWidth: 32
                                    Layout.preferredHeight: 32
                                    user: memberRow.modelData.user || null
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6

                                        Label {
                                            text: memberRow.modelData.displayName || memberRow.modelData.userId
                                            textFormat: Text.PlainText
                                            elide: Text.ElideRight
                                            Layout.maximumWidth: Math.max(80, memberContent.width - 140)
                                            font.pixelSize: 14
                                            font.weight: Font.Medium
                                            color: Theme.primary(drawer.palette)
                                        }

                                        UserStatusEmoji {
                                            Layout.preferredWidth: 15
                                            Layout.preferredHeight: 15
                                            user: memberRow.modelData.user || null
                                            visible: !!memberRow.modelData.user && (memberRow.modelData.statusEmoji || "").length > 0
                                        }

                                        Label {
                                            Layout.fillWidth: true
                                            visible: (memberRow.modelData.username || "").length > 0
                                                     && memberRow.modelData.username !== memberRow.modelData.displayName
                                            text: "@" + (memberRow.modelData.username || "")
                                            textFormat: Text.PlainText
                                            elide: Text.ElideRight
                                            font.pixelSize: 12
                                            color: Theme.muted(drawer.palette)
                                        }
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        visible: text.length > 0
                                        text: memberRow.modelData.title || ""
                                        textFormat: Text.PlainText
                                        elide: Text.ElideRight
                                        font.pixelSize: 12
                                        color: Theme.secondary(drawer.palette)
                                    }
                                }

                                ToolButton {
                                    Layout.preferredHeight: 28
                                    visible: memberHover.hovered && (memberRow.modelData.userId || "").length > 0
                                    text: qsTr("Message")
                                    font.pixelSize: 12
                                    focusPolicy: Qt.NoFocus
                                    onClicked: {
                                        if (drawer.teamId !== navigationState.teamId) {
                                            window.activateWorkspaceForJump(drawer.teamId, null, "", "")
                                        }
                                        slackClient.openChat(drawer.teamId, [memberRow.modelData.userId])
                                        drawer.close()
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
