import QtQuick
import QtQuick.Controls

RoundButton {
    id: emojiButton
    property int iconPixelSize: 0
    font.bold: true
    font.italic: false
    font.underline: false

    contentItem: Label {
        text: emojiButton.text
        font.family: imagesCache.emojiFontFamily
        font.bold: emojiButton.font.bold
        font.pixelSize: emojiButton.iconPixelSize > 0
                        ? emojiButton.iconPixelSize
                        : (emojiButton.font.pixelSize > 0
                           ? emojiButton.font.pixelSize
                           : Math.max(18, Math.round(Math.min(emojiButton.availableWidth, emojiButton.availableHeight) * 0.62)))
        renderType: Text.QtRendering
        verticalAlignment: Text.AlignVCenter
        horizontalAlignment: Text.AlignHCenter
    }
}
