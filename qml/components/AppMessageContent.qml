import QtQuick
import QtQuick.Controls
import ".."

Column {
    id: content
    required property var parts
    required property var chatModel
    required property Item focusTarget
    signal openInSlack()
    spacing: 5
    visible: parts.length > 0

    Repeater {
        model: content.parts
        Loader {
            id: part
            required property var modelData
            width: content.width
            sourceComponent: {
                switch (modelData.kind) {
                case "mrkdwn": return formatted
                case "divider": return divider
                case "actions": return action
                case "image": return picture
                default: return plain
                }
            }
            Component {
                id: plain
                Label {
                    text: part.modelData.text
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    font.bold: part.modelData.kind === "header"
                }
            }
            Component {
                id: formatted
                MessageBody { message: part.modelData.text; chatModel: content.chatModel; focusTarget: content.focusTarget }
            }
            Component {
                id: divider
                Rectangle { implicitHeight: 1; color: Theme.divider(palette) }
            }
            Component {
                id: action
                Item {
                    implicitHeight: choices.implicitHeight
                    ComboBox {
                        id: choices
                        width: Math.min(parent.width, 320)
                        model: part.modelData.items
                        textRole: "text"
                        currentIndex: -1
                        displayText: qsTr("Actions")
                        Accessible.name: displayText
                        delegate: ItemDelegate {
                            id: option
                            required property int index
                            required property var modelData
                            width: choices.popup.availableWidth
                            highlighted: choices.highlightedIndex === index
                            text: modelData.url ? modelData.text : qsTr("%1 (open in Slack)").arg(modelData.text)
                            contentItem: Label {
                                text: imagesCache.emojiLabel(option.text)
                                textFormat: Text.StyledText
                                wrapMode: Text.Wrap
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                        onActivated: function(index) {
                            const choice = model[index]
                            currentIndex = -1
                            if (choice.url)
                                slackClient.openExternalUrl(choice.url)
                            else
                                content.openInSlack()
                        }
                    }
                }
            }
            Component {
                id: picture
                Column {
                    Image {
                        width: Math.min(parent.width, implicitWidth)
                        height: implicitWidth > 0 ? Math.min(300, width * implicitHeight / implicitWidth) : 0
                        source: "image://emoji/slack/" + part.modelData.url
                        asynchronous: true
                        fillMode: Image.PreserveAspectFit
                        Accessible.name: part.modelData.text
                        id: image
                    }
                    Label {
                        width: parent.width
                        visible: image.status !== Image.Ready
                        text: part.modelData.text
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                    }
                }
            }
        }
    }
}
