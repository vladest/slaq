import QtQuick
import QtQuick.Controls
import com.iskrembilen 1.0

Control {
    id: root
    property User user: null
    property bool showNoImage: false

    readonly property string emojiName: (user != null && user.statusEmoji.length > 2)
                                        ? user.statusEmoji.slice(1, -1) : ""
    readonly property bool isCustom: emojiName.length > 0 && ImagesCache.isCustomEmoji(emojiName)

    hoverEnabled: true
    ToolTip.delay: 100
    ToolTip.visible: hovered && user != null && user.status !== ""
    ToolTip.text: user != null ? user.status : ""

    Image {
        id: image
        anchors.fill: parent
        sourceSize: Qt.size(parent.width, parent.height)
        visible: root.isCustom || (root.emojiName.length === 0 && root.showNoImage)
        smooth: true
        cache: true
        fillMode: Image.PreserveAspectFit
        source: root.isCustom
                ? "image://emoji/" + root.emojiName
                : (root.emojiName.length === 0 && root.showNoImage ? "qrc:/icons/no-image.png" : "")
    }
    Label {
        anchors.fill: parent
        visible: root.emojiName.length > 0 && !root.isCustom
        text: root.emojiName.length > 0 ? ImagesCache.getEmojiByName(root.emojiName) : ""
        font.family: ImagesCache.emojiFontFamily
        font.pixelSize: parent.height - 2
        font.italic: false
        font.underline: false
        renderType: Text.QtRendering
        verticalAlignment: Text.AlignVCenter
        horizontalAlignment: Text.AlignHCenter
    }
}
