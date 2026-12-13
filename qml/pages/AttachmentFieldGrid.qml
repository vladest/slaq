import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import ".."
import "../components"

Row {
    required property var chatModel
    property alias fieldList: repeater.model

    id: grid
    spacing: Theme.paddingLarge

    Repeater {
        id: repeater

        Column {
            id: field
            required property var modelData
            width: grid.width / (modelData?.fieldIsShort ? 2 : 1)

            SlaqTextTooltips {
                width: parent.width
                font.pointSize: Theme.fontSizeTiny
                chat: grid.chatModel
                font.weight: Font.Bold
                renderType: Text.QtRendering
                textFormat: Text.RichText
                text: field.modelData?.fieldTitle ?? ""
            }
            SlaqTextTooltips {
                width: parent.width
                font.pointSize: Theme.fontSizeTiny
                chat: grid.chatModel
                font.weight: Font.Normal
                renderType: Text.QtRendering
                textFormat: Text.RichText
                text: field.modelData?.fieldValue ?? ""
            }
        }
    }
}
