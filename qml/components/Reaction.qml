import QtQuick
import QtQuick.Controls
import SlaqQmlModels 1.0
import ".."

AbstractButton {
    id: control

    property var reaction
    property string selfUserId: ""

    readonly property bool isCustom: reaction != null && reaction.emojiInfo != null
                                     && (reaction.emojiInfo.imagesExist & EmojiInfo.ImageSlackTeam) !== 0
    readonly property bool reactedByMe: reaction != null && reaction.userIds != null
                                        && selfUserId.length > 0
                                        && reaction.userIds.indexOf(selfUserId) !== -1

    implicitHeight: 26
    implicitWidth: Math.max(42, pillRow.implicitWidth + 16)
    padding: 0
    hoverEnabled: true

    ToolTip.text: reaction != null
                  ? (":" + reaction.name + ":"
                     + (reaction.users && reaction.users.length > 0 ? ("\n" + reaction.users.join(", ")) : ""))
                  : ""
    ToolTip.delay: 400
    ToolTip.timeout: 5000
    ToolTip.visible: hovered && ToolTip.text.length > 0

    onClicked: {
        if (!reaction) {
            return
        }
        if (reactedByMe) {
            slackClient.deleteReaction(teamRoot.workspaceId, channel.id, SlackTimestamp, reaction.name)
        } else {
            slackClient.addReaction(teamRoot.workspaceId, channel.id, SlackTimestamp, reaction.name)
        }
    }

    contentItem: Item {
        Row {
            id: pillRow
            anchors.centerIn: parent
            spacing: 5

            Image {
                anchors.verticalCenter: parent.verticalCenter
                width: 16
                height: 16
                sourceSize: Qt.size(16, 16)
                smooth: true
                cache: true
                fillMode: Image.PreserveAspectFit
                visible: control.isCustom
                source: control.isCustom ? "image://emoji/" + reaction.name : ""
            }

            Label {
                id: emojiLabel
                anchors.verticalCenter: parent.verticalCenter
                visible: !control.isCustom
                text: (reaction != null && reaction.emojiInfo != null && reaction.emojiInfo.unified !== "")
                      ? reaction.emojiInfo.unified
                      : (reaction != null ? (":" + reaction.name + ":") : "")
                font.family: (reaction != null && reaction.emojiInfo != null && reaction.emojiInfo.unified !== "")
                             ? imagesCache.emojiFontFamily : font.family
                font.pixelSize: 16
                renderType: Text.QtRendering
                verticalAlignment: Text.AlignVCenter
                horizontalAlignment: Text.AlignHCenter
            }

            Label {
                id: countLabel
                anchors.verticalCenter: parent.verticalCenter
                font.pixelSize: 12
                font.weight: control.reactedByMe ? Font.DemiBold : Font.Medium
                color: control.reactedByMe ? "#1d9bd1" : control.palette.windowText
                renderType: Text.QtRendering
                text: reaction != null ? reaction.usersCount : 0
            }
        }
    }

    background: Rectangle {
        radius: height / 2
        color: control.reactedByMe
               ? (control.hovered ? Qt.rgba(0.114, 0.608, 0.820, 0.28) : Qt.rgba(0.114, 0.608, 0.820, 0.18))
               : (control.hovered
                  ? Qt.rgba(control.palette.windowText.r, control.palette.windowText.g, control.palette.windowText.b, 0.14)
                  : Qt.rgba(control.palette.windowText.r, control.palette.windowText.g, control.palette.windowText.b, 0.08))
        border.width: 1
        border.color: control.reactedByMe
                      ? "#1d9bd1"
                      : (control.hovered
                         ? Qt.rgba(control.palette.windowText.r, control.palette.windowText.g, control.palette.windowText.b, 0.22)
                         : "transparent")

        Behavior on color { ColorAnimation { duration: 100 } }
        Behavior on border.color { ColorAnimation { duration: 100 } }
    }

    HoverHandler {
        cursorShape: Qt.PointingHandCursor
    }
}
