import QtQuick
import com.iskrembilen 1.0

HoverHandler {
    id: hover
    required property User user
    enabled: !!user
    cursorShape: Qt.PointingHandCursor

    function updateCard() {
        if (hovered && user)
            mentionProfileCard.requestFor(parent, user, point.position.x, point.position.y)
        else
            mentionProfileCard.leave(parent)
    }
    onHoveredChanged: updateCard()
    onUserChanged: if (hovered) updateCard()
}
