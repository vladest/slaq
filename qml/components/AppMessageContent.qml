import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ".."

Column {
    id: content
    required property var parts
    required property var chatModel
    required property Item focusTarget
    property bool selectionEnabled: false
    signal openInSlack()
    spacing: 5
    visible: parts.length > 0

    component ActionChoices: ComboBox {
        popup.closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent | Popup.CloseMultiple
        id: choices
        required property var options
        model: options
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

    Repeater {
        model: content.parts
        Loader {
            id: part
            required property var modelData
            width: content.width
            sourceComponent: {
                if (modelData.choices) return sectionWithMenu
                switch (modelData.kind) {
                case "mrkdwn": return formatted
                case "divider": return divider
                case "context": return contextRow
                case "actions": return action
                case "image": return picture
                default: return plain
                }
            }
            Component {
                id: plain
                Label {
                    text: part.modelData.text
                    readonly property bool linkedHeader: part.modelData.kind === "linkedHeader"
                    textFormat: linkedHeader ? Text.StyledText : Text.PlainText
                    wrapMode: Text.Wrap
                    font.bold: linkedHeader || part.modelData.kind === "header"
                    onLinkActivated: function(link) { slackClient.openExternalUrl(link) }
                }
            }
            Component {
                id: formatted
                MessageBody {
                    message: part.modelData.text
                    chatModel: content.chatModel
                    focusTarget: content.focusTarget
                    selectionEnabled: content.selectionEnabled
                }
            }
            Component {
                id: divider
                Rectangle { implicitHeight: 1; color: Theme.divider(palette) }
            }
            Component {
                id: contextRow
                Flow {
                    id: metadata
                    spacing: 12
                    Repeater {
                        model: part.modelData.items
                        RowLayout {
                            id: entry
                            required property var modelData
                            // A lone caption wraps to the message pane; adjacent fields stay compact.
                            width: part.modelData.items.length === 1 ? metadata.width
                                                                     : Math.min(implicitWidth, metadata.width)
                            spacing: 5

                            Image {
                                visible: !!entry.modelData.url
                                Layout.preferredWidth: 20
                                Layout.preferredHeight: 20
                                source: visible ? "image://emoji/slack/" + entry.modelData.url : ""
                                sourceSize: Qt.size(20, 20)
                                fillMode: Image.PreserveAspectFit
                                asynchronous: true
                                Accessible.name: entry.modelData.alt ?? entry.modelData.text
                                ToolTip.text: Accessible.name
                                ToolTip.visible: iconHover.hovered && ToolTip.text.length > 0
                                HoverHandler { id: iconHover }
                            }
                            Loader {
                                Layout.fillWidth: true
                                visible: active
                                active: entry.modelData.kind !== "image"
                                sourceComponent: entry.modelData.kind === "mrkdwn" ? formattedText : plainText
                                Component {
                                    id: formattedText
                                    SlaqTextTooltips {
                                        text: entry.modelData.text
                                        selectByMouse: content.selectionEnabled
                                        chat: content.chatModel
                                        itemFocusOnUnselect: content.focusTarget
                                    }
                                }
                                Component {
                                    id: plainText
                                    Label {
                                        text: entry.modelData.text
                                        textFormat: Text.PlainText
                                        wrapMode: Text.Wrap
                                    }
                                }
                            }
                        }
                    }
                }
            }
            Component {
                id: sectionWithMenu
                Item {
                    implicitHeight: sectionLayout.implicitHeight
                    RowLayout {
                        id: sectionLayout
                        width: Math.min(parent.width, 760)
                        spacing: 8
                        Loader {
                            Layout.fillWidth: true
                            sourceComponent: part.modelData.kind === "mrkdwn" ? formatted : plain
                        }
                        ActionChoices {
                            id: overflow
                            options: part.modelData.choices
                            Layout.preferredWidth: 36
                            Layout.preferredHeight: 24
                            Accessible.name: qsTr("More actions")
                            displayText: "…"
                            indicator: Item {}
                            padding: 0
                            contentItem: Label {
                                text: overflow.displayText
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            popup.width: Math.min(320, content.width)
                        }
                    }
                }
            }
            Component {
                id: action
                Item {
                    implicitHeight: choices.implicitHeight
                    ActionChoices {
                        id: choices
                        width: Math.min(parent.width, 320)
                        options: part.modelData.items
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
