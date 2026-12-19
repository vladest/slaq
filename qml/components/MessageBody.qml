import QtQuick
import QtQuick.Controls
import ".."

Column {
    id: body
    required property string message
    required property var chatModel
    required property Item focusTarget
    property bool edited: false
    property bool action: false
    property bool selectionEnabled: false
    spacing: 7

    function sections(text) {
        const result = []
        const fence = /```([\s\S]*?)```/g
        function prose(value) {
            for (const part of value.replace(/^\n+|\n+$/g, "").split(/\n[ \t]*\n+|\n(?=[•*-] )/)) {
                if (part.length) result.push({code: false, value: part})
            }
        }
        let start = 0
        let match
        while ((match = fence.exec(text)) !== null) {
            prose(text.slice(start, match.index))
            result.push({code: true, value: match[1].replace(/^\n|\n$/g, "")
                         .replace(/&lt;/g, "<").replace(/&gt;/g, ">").replace(/&amp;/g, "&")})
            start = fence.lastIndex
        }
        prose(text.slice(start))
        return result
    }

    Repeater {
        model: body.sections(body.message)
        Loader {
            id: part
            required property var modelData
            width: body.width
            sourceComponent: modelData.code ? codeBlock : proseBlock
            Component {
                id: proseBlock
                SlaqTextTooltips {
                    text: part.modelData.value
                    chat: body.chatModel
                    itemFocusOnUnselect: body.focusTarget
                    selectByMouse: body.selectionEnabled
                    font.pixelSize: 14
                    font.italic: body.edited
                    font.underline: body.action
                    lineHeight: 1.45
                }
            }
            Component {
                id: codeBlock
                Rectangle {
                    implicitHeight: code.implicitHeight + 22
                    color: Theme.dark(window.palette) ? "#232529" : "#f4f5f6"
                    border.color: Theme.dark(window.palette) ? "#35373b" : "#d6d7da"
                    radius: 6
                    TextEdit {
                        id: code
                        x: 11
                        y: 11
                        width: parent.width - 22
                        text: "<pre style='margin:0; white-space:pre-wrap; line-height:145%'>" +
                              part.modelData.value.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;") + "</pre>"
                        textFormat: TextEdit.RichText
                        readOnly: true
                        selectByMouse: body.selectionEnabled
                        wrapMode: TextEdit.WrapAnywhere
                        font.family: "monospace"
                        font.pixelSize: 13
                        color: window.palette.text
                    }
                }
            }
        }
    }
}
