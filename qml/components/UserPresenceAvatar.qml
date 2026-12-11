import QtQuick
import com.iskrembilen 1.0
import ".."

RoundedAvatar {
    id: avatar
    required property User user
    readonly property bool showPresence: !!user && !user.isBot && user.userId !== "USLACKBOT"

    implicitWidth: 22
    implicitHeight: 22
    radius: 5
    name: user ? user.fullName || user.username || user.userId : ""
    source: user && user.avatarUrl.toString() ? "image://emoji/slack/" + user.avatarUrl : ""

    Rectangle {
        id: dot
        readonly property int presence: avatar.user ? avatar.user.presence : User.Unknown
        visible: avatar.showPresence && (presence === User.Active || presence === User.Away || presence === User.Dnd)
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        width: 9
        height: 9
        radius: width / 2
        border.width: 1
        border.color: avatar.palette.window
        color: presence === User.Active ? "#2bac76" : presence === User.Dnd ? "#d95865" : Theme.secondary(avatar.palette)

        Rectangle {
            anchors.centerIn: parent
            visible: dot.presence !== User.Active
            width: 5
            height: dot.presence === User.Away ? 5 : 1
            radius: height / 2
            color: avatar.palette.window
        }
    }
}
