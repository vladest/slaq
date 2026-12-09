import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.iskrembilen 1.0
import ".."

Column {
    id: huddleSection
    required property string teamId
    required property var chats
    property int revision: 0
    readonly property var rooms: {
        huddleSection.revision
        return slackClient && teamId ? slackClient.activeHuddles(teamId) : []
    }
    property string selectedId: ""
    readonly property var selectedRoom: rooms.find(room => room.id === selectedId)
    onSelectedRoomChanged: if (!selectedRoom) card.close()

    function roomTitle(room) {
        if (room.name) return room.name
        const channel = room.channel ? slackClient.getChannel(teamId, room.channel) : null
        return channel ? channel.readableName || channel.name : qsTr("Huddle")
    }
    function countLabel(room) {
        const count = room.participants ? room.participants.length : 0
        return count === 1 ? qsTr("1 participant") : qsTr("%1 participants").arg(count)
    }
    function showRoom(id) {
        selectedId = id
        card.open()
    }
    Connections {
        target: slackClient
        function onHuddlesChanged(teamId) {
            if (teamId === huddleSection.teamId)
                ++huddleSection.revision
        }
    }

    ItemDelegate {
        id: heading
        width: parent.width
        height: 32
        checkable: true
        contentItem: RowLayout {
            spacing: 8
            SidebarIcon { symbol: "headphones"; stroke: Theme.muted(heading.palette) }
            Label { Layout.fillWidth: true; text: qsTr("Huddles") }
            Label { visible: huddleSection.rooms.length > 0; text: huddleSection.rooms.length }
        }
        Accessible.name: qsTr("Huddles")
    }
    Label {
        visible: heading.checked && !huddleSection.rooms.length
        leftPadding: 12
        text: qsTr("No active huddles")
        color: Theme.muted(palette)
    }
    ListView {
        id: roomList
        width: parent.width
        height: visible ? Math.min(contentHeight, huddleSection.parent.height * 0.3) : 0
        visible: heading.checked && count > 0
        clip: true
        model: huddleSection.rooms
        ScrollBar.vertical: ScrollBar {}
        delegate: ItemDelegate {
            id: row
            required property var modelData
            width: ListView.view.width
            height: 46
            hoverEnabled: true
            contentItem: Column {
                Label { width: parent.width; textFormat: Text.PlainText; text: huddleSection.roomTitle(row.modelData); elide: Text.ElideRight }
                Label { text: huddleSection.countLabel(row.modelData); font.pixelSize: 12; color: Theme.muted(palette) }
            }
            onClicked: huddleSection.showRoom(modelData.id)
            onHoveredChanged: {
                if (hovered && !card.visible) hoverDelay.restart()
                else hoverDelay.stop()
            }
            Timer {
                id: hoverDelay
                interval: 400
                onTriggered: huddleSection.showRoom(row.modelData.id)
            }
        }
    }

    Popup {
        id: card
        x: huddleSection.width
        width: Math.min(320, Overlay.overlay ? Overlay.overlay.width - 16 : 320)
        margins: 8
        padding: 14
        focus: true
        contentItem: ColumnLayout {
            spacing: 6
            RowLayout {
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    font.bold: true
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    text: huddleSection.selectedRoom ? huddleSection.roomTitle(huddleSection.selectedRoom) : ""
                }
                ToolButton { text: "×"; Accessible.name: qsTr("Close huddle details"); onClicked: card.close() }
            }
            Label {
                readonly property double started: huddleSection.selectedRoom?.date_start || 0
                visible: started > 0
                text: qsTr("Started %1").arg(new Date(started * 1000).toLocaleString(Qt.locale(), Locale.ShortFormat))
            }
            Label {
                readonly property string creator: huddleSection.selectedRoom?.created_by || ""
                readonly property User user: creator && huddleSection.chats ? huddleSection.chats.mentionUser(creator) : null
                visible: !!creator
                Layout.fillWidth: true
                textFormat: Text.PlainText
                elide: Text.ElideRight
                text: qsTr("Started by %1").arg(user?.fullName || user?.username || creator)
            }
            Label { text: huddleSection.selectedRoom ? huddleSection.countLabel(huddleSection.selectedRoom) : "" }
            ListView {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(contentHeight, (Overlay.overlay?.height || 600) * 0.4)
                clip: true
                model: huddleSection.selectedRoom?.participants || []
                ScrollBar.vertical: ScrollBar {}
                delegate: RowLayout {
                    id: person
                    required property string modelData
                    readonly property User user: huddleSection.chats ? huddleSection.chats.mentionUser(modelData) : null
                    readonly property string displayName: user?.fullName || user?.username || modelData
                    width: ListView.view.width
                    height: 42
                    RoundedAvatar {
                        Layout.preferredWidth: 32
                        Layout.preferredHeight: 32
                        name: person.displayName
                        source: person.user?.avatarUrl.toString() ? "image://emoji/slack/" + person.user.avatarUrl : ""
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        Label { Layout.fillWidth: true; textFormat: Text.PlainText; text: person.displayName; elide: Text.ElideRight }
                        Label {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: person.user?.status || (person.user?.presence === User.Active ? qsTr("Active")
                                : person.user?.presence === User.Away ? qsTr("Away")
                                : person.user?.presence === User.Dnd ? qsTr("Do not disturb") : "")
                            visible: text.length > 0
                            elide: Text.ElideRight
                            color: Theme.muted(palette)
                            font.pixelSize: 12
                        }
                    }
                    UserStatusEmoji { user: person.user; Layout.preferredWidth: 16; Layout.preferredHeight: 16 }
                }
            }
            Button {
                text: qsTr("Join in browser")
                visible: !!huddleSection.selectedRoom?.link
                ToolTip.visible: hovered
                ToolTip.text: huddleSection.selectedRoom?.link || ""
                onClicked: slackClient.openExternalUrl(huddleSection.selectedRoom.link)
            }
        }
    }
}
