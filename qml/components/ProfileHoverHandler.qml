import QtQuick
import com.iskrembilen 1.0

HoverHandler {
    id: hover
    required property User user
    enabled: !!user
    cursorShape: Qt.PointingHandCursor

    property Timer delay: Timer {
        interval: 300
        onTriggered: {
            if (hover.hovered && hover.user)
                mentionProfileCard.showFor(hover.parent, hover.user, hover.point.position.x, hover.point.position.y)
        }
    }
    onHoveredChanged: {
        if (hovered) {
            delay.restart()
        } else {
            delay.stop()
            mentionProfileCard.leave(parent)
        }
    }
    onUserChanged: {
        if (hovered && user)
            delay.restart()
    }
}
