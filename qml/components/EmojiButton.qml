import QtQuick
import QtQuick.Controls

Button {
    id: emojiButton
    property int iconPixelSize: 0
    leftPadding: 6
    rightPadding: 6
    topPadding: 4
    bottomPadding: 4
    display: AbstractButton.TextOnly
    contentItem: Label {
        text: emojiButton.text
        font.family: ImagesCache.emojiFontFamily
        font.bold: emojiButton.font.bold
        font.pixelSize: emojiButton.iconPixelSize > 0
                        ? emojiButton.iconPixelSize
                        : (emojiButton.font.pixelSize > 0
                           ? emojiButton.font.pixelSize
                           : Math.max(20, Math.round(Math.min(emojiButton.availableWidth, emojiButton.availableHeight) * 0.65)))
        renderType: Text.QtRendering
        verticalAlignment: Text.AlignVCenter
        horizontalAlignment: Text.AlignHCenter
    }
}
