import QtQuick
import QtQuick.Controls
import ".."

Item {
    id: imageItem
    property bool expanded: false
    width: expanded ? expandedImageWidth - Theme.paddingLarge * 4 : fileshare.thumb_360_size.width
    height: expanded ? width / (fileshare.original_size.width / fileshare.original_size.height) : fileshare.thumb_360_size.height

    Image {
        id: thumbImage
        anchors.fill: parent
        asynchronous: true
        fillMode: Image.PreserveAspectFit
        source: "team://" + teamRoot.workspaceId + "/" + fileshare.thumb_360
        sourceSize: fileshare.thumb_360_size
        visible: !imageItem.expanded
    }

    AnimatedImage {
        id: fullImage
        anchors.fill: parent
        //to preserve memory, cache is turned off, so to see animation again need to re-expand image
        //TODO: create settings to change the behavior
        source: imageItem.expanded ? "team://" + teamRoot.workspaceId + "/" + fileshare.url_private : ""
        asynchronous: true
        fillMode: Image.PreserveAspectFit
        visible: imageItem.expanded
        playing: imageItem.expanded && frameCount > 1 && Qt.application.state === Qt.ApplicationActive
        cache: false
        smooth: true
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
            pageStack.setSource(Qt.resolvedUrl("SlackImage.qml"), {"model": fileshare, "teamId": teamRoot.workspaceId})
        } else {
            imageItem.expanded = !imageItem.expanded
        }
    }

    function hovered(mouseArea) {
        mouseArea.cursorShape = imageItem.expanded ? Qt.ArrowCursor : Qt.WhatsThisCursor
        fader.visible = mouseArea.containsMouse
    }
}
