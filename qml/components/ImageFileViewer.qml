import QtQuick
import QtQuick.Controls
import ".."

Item {
    id: imageItem
    property bool expanded: false
    width: expanded ? Math.max(1, expandedImageWidth - Theme.paddingLarge * 4) : Math.max(1, fileshare.thumb_360_size.width)
    height: expanded ? width * Math.max(1, fileshare.original_size.height) / Math.max(1, fileshare.original_size.width) : fileshare.thumb_360_size.height

    Image {
        id: thumbImage
        anchors.fill: parent
        asynchronous: true
        fillMode: Image.PreserveAspectFit
        source: "team://" + teamRoot.workspaceId + "/" + (fileshare.thumb_360.toString() || fileshare.imagePreviewUrl.toString() || fileshare.url_private)
        sourceSize: fileshare.thumb_360_size
        visible: !imageItem.expanded
    }

    AttachmentImage {
        id: fullImage
        anchors.fill: parent
        file: fileshare
        teamId: teamRoot.workspaceId
        active: imageItem.expanded
        visible: active
    }

    ProgressBar {
        anchors.centerIn: parent
        opacity: value < 1
        value: imageItem.expanded ? fullImage.progress : thumbImage.progress
        Behavior on opacity { NumberAnimation { duration: 250 } }
    }

    Rectangle {
        id: fader
        anchors.fill: thumbImage
        color: Qt.rgba(1, 1, 1, 0.1)
        visible: false
    }

    function clicked() {
        if (slackClient.isDevice) {
            pageStack.setSource(Qt.resolvedUrl("../pages/SlackImage.qml"), {"model": fileshare, "teamId": teamRoot.workspaceId})
        } else {
            imageItem.expanded = !imageItem.expanded
        }
    }

    function hovered(mouseArea) {
        mouseArea.cursorShape = mouseArea.containsMouse ? Qt.PointingHandCursor : Qt.ArrowCursor
        fader.visible = mouseArea.containsMouse
    }
}
