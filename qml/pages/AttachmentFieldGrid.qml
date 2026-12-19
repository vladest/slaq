import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import ".."
import "../components"

Flow {
    id: grid
    required property var chatModel
    property bool selectionEnabled: false
    property alias fieldList: repeater.model

    spacing: Theme.paddingMedium

    Repeater {
        id: repeater

        Column {
            id: field
            required property var modelData
            width: modelData?.fieldIsShort
                   ? Math.max(120, Math.floor((grid.width - grid.spacing) / 2))
                   : grid.width
            spacing: 2

            SlaqTextTooltips {
                width: parent.width
                font.pixelSize: 12
                chat: grid.chatModel
                font.weight: Font.Bold
                selectByMouse: grid.selectionEnabled
                wrapMode: Text.Wrap
                renderType: Text.QtRendering
                textFormat: Text.RichText
                text: field.modelData?.fieldTitle ?? ""
            }
            SlaqTextTooltips {
                width: parent.width
                font.pixelSize: 12
                chat: grid.chatModel
                font.weight: Font.Normal
                selectByMouse: grid.selectionEnabled
                wrapMode: Text.Wrap
                renderType: Text.QtRendering
                textFormat: Text.RichText
                text: field.modelData?.fieldValue ?? ""
            }
        }
    }
}
