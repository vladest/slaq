import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: stylePopup

    property var composer: null
    signal restoreFocus()

    width: 284
    padding: 10
    modal: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside | Popup.CloseMultiple

    readonly property var textColors: [
        { name: qsTr("Default"), color: "" },
        { name: qsTr("Red"), color: "#e01e5a" },
        { name: qsTr("Orange"), color: "#e8912d" },
        { name: qsTr("Yellow"), color: "#ecb22e" },
        { name: qsTr("Green"), color: "#2bac76" },
        { name: qsTr("Blue"), color: "#1d9bd1" },
        { name: qsTr("Purple"), color: "#9b59b6" },
        { name: qsTr("Gray"), color: "#9a9ca0" }
    ]

    readonly property var highlightColors: [
        { name: qsTr("None"), color: "" },
        { name: qsTr("Yellow"), color: "#55ecb22e" },
        { name: qsTr("Green"), color: "#442bac76" },
        { name: qsTr("Blue"), color: "#441d9bd1" },
        { name: qsTr("Pink"), color: "#44e01e5a" },
        { name: qsTr("Purple"), color: "#449b59b6" }
    ]

    readonly property var fontChoices: [
        { label: qsTr("Default"), family: "" },
        { label: qsTr("Sans-serif"), family: "sans-serif" },
        { label: qsTr("Serif"), family: "serif" },
        { label: qsTr("Monospace"), family: "monospace" }
    ]

    readonly property var accentColors: [
        { name: qsTr("None"), color: "" },
        { name: qsTr("Blue"), color: "#1d9bd1" },
        { name: qsTr("Green"), color: "#2bac76" },
        { name: qsTr("Amber"), color: "#ecb22e" },
        { name: qsTr("Red"), color: "#e01e5a" },
        { name: qsTr("Purple"), color: "#9b59b6" }
    ]

    background: Rectangle {
        radius: 8
        color: stylePopup.palette.window
        border.width: 1
        border.color: Qt.rgba(stylePopup.palette.windowText.r, stylePopup.palette.windowText.g, stylePopup.palette.windowText.b, 0.22)
    }

    contentItem: ColumnLayout {
        spacing: 8

        // Paragraph & Heading styles
        Label {
            text: qsTr("Paragraph style")
            font.pixelSize: 11
            font.weight: Font.DemiBold
            opacity: 0.65
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 4

            Repeater {
                model: [
                    { label: qsTr("Normal"), level: 0, px: 12, bold: false },
                    { label: "H1", level: 1, px: 15, bold: true },
                    { label: "H2", level: 2, px: 14, bold: true },
                    { label: "H3", level: 3, px: 13, bold: true }
                ]
                delegate: ComposerToolbarButton {
                    Layout.fillWidth: true
                    implicitHeight: 28
                    text: modelData.label
                    iconSize: modelData.px
                    boldLabel: modelData.bold
                    active: composer != null && composer.headingLevel === modelData.level
                    onClicked: {
                        if (composer) {
                            composer.setHeadingLevel(modelData.level)
                        }
                        stylePopup.close()
                        stylePopup.restoreFocus()
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: stylePopup.palette.windowText
            opacity: 0.12
        }

        // Font family
        Label {
            text: qsTr("Font family")
            font.pixelSize: 11
            font.weight: Font.DemiBold
            opacity: 0.65
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 4
            rowSpacing: 4

            Repeater {
                model: stylePopup.fontChoices
                delegate: AbstractButton {
                    id: fontBtn
                    Layout.fillWidth: true
                    implicitHeight: 26
                    hoverEnabled: true
                    readonly property bool isCurrent: composer != null && composer.fontFamily === modelData.family
                    background: Rectangle {
                        radius: 4
                        color: fontBtn.isCurrent
                               ? Qt.rgba(0.114, 0.608, 0.820, 0.22)
                               : (fontBtn.hovered ? Qt.rgba(stylePopup.palette.windowText.r, stylePopup.palette.windowText.g, stylePopup.palette.windowText.b, 0.10) : "transparent")
                        border.width: fontBtn.isCurrent ? 1 : 0
                        border.color: "#1d9bd1"
                    }
                    contentItem: Label {
                        text: modelData.label
                        font.family: modelData.family.length > 0 ? modelData.family : fontBtn.font.family
                        font.pixelSize: 12
                        color: fontBtn.isCurrent ? "#1d9bd1" : stylePopup.palette.windowText
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    onClicked: {
                        if (composer) {
                            composer.setFontFamily(modelData.family)
                        }
                        stylePopup.close()
                        stylePopup.restoreFocus()
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: stylePopup.palette.windowText
            opacity: 0.12
        }

        // Text color
        Label {
            text: qsTr("Text color")
            font.pixelSize: 11
            font.weight: Font.DemiBold
            opacity: 0.65
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Repeater {
                model: stylePopup.textColors
                delegate: AbstractButton {
                    id: colorBtn
                    implicitWidth: 24
                    implicitHeight: 24
                    hoverEnabled: true
                    ToolTip.visible: hovered
                    ToolTip.delay: 300
                    ToolTip.text: modelData.name
                    background: Rectangle {
                        radius: 12
                        color: modelData.color.length > 0 ? modelData.color : "transparent"
                        border.width: colorBtn.hovered ? 2 : 1
                        border.color: colorBtn.hovered
                                      ? "#1d9bd1"
                                      : Qt.rgba(stylePopup.palette.windowText.r, stylePopup.palette.windowText.g, stylePopup.palette.windowText.b, 0.35)
                        Label {
                            visible: modelData.color.length === 0
                            anchors.centerIn: parent
                            text: "A"
                            font.pixelSize: 12
                            font.bold: true
                        }
                    }
                    onClicked: {
                        if (composer) {
                            if (modelData.color.length === 0) {
                                composer.clearTextColor()
                            } else {
                                composer.setTextColor(modelData.color)
                            }
                        }
                        stylePopup.close()
                        stylePopup.restoreFocus()
                    }
                }
            }
        }

        // Highlight color
        Label {
            text: qsTr("Highlight")
            font.pixelSize: 11
            font.weight: Font.DemiBold
            opacity: 0.65
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Repeater {
                model: stylePopup.highlightColors
                delegate: AbstractButton {
                    id: hlBtn
                    implicitWidth: 24
                    implicitHeight: 24
                    hoverEnabled: true
                    ToolTip.visible: hovered
                    ToolTip.delay: 300
                    ToolTip.text: modelData.name
                    background: Rectangle {
                        radius: 4
                        color: modelData.color.length > 0 ? modelData.color : "transparent"
                        border.width: hlBtn.hovered ? 2 : 1
                        border.color: hlBtn.hovered
                                      ? "#1d9bd1"
                                      : Qt.rgba(stylePopup.palette.windowText.r, stylePopup.palette.windowText.g, stylePopup.palette.windowText.b, 0.30)
                        Label {
                            visible: modelData.color.length === 0
                            anchors.centerIn: parent
                            text: "∅"
                            font.pixelSize: 12
                        }
                    }
                    onClicked: {
                        if (composer) {
                            if (modelData.color.length === 0) {
                                composer.clearHighlightColor()
                            } else {
                                composer.setHighlightColor(modelData.color)
                            }
                        }
                        stylePopup.close()
                        stylePopup.restoreFocus()
                    }
                }
            }
        }

        // Slack Message Accent Stripe Color
        Label {
            text: qsTr("Message accent color (Slack)")
            font.pixelSize: 11
            font.weight: Font.DemiBold
            opacity: 0.65
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Repeater {
                model: stylePopup.accentColors
                delegate: AbstractButton {
                    id: accBtn
                    implicitWidth: 24
                    implicitHeight: 24
                    hoverEnabled: true
                    readonly property bool selected: composer != null
                                                     && ((modelData.color === "" && !composer.accentColor.a)
                                                         || (modelData.color !== "" && Qt.colorEqual(composer.accentColor, modelData.color)))
                    ToolTip.visible: hovered
                    ToolTip.delay: 300
                    ToolTip.text: modelData.name
                    background: Rectangle {
                        radius: 4
                        color: modelData.color.length > 0 ? modelData.color : "transparent"
                        border.width: accBtn.selected || accBtn.hovered ? 2 : 1
                        border.color: accBtn.selected ? stylePopup.palette.windowText
                                                      : Qt.rgba(stylePopup.palette.windowText.r, stylePopup.palette.windowText.g, stylePopup.palette.windowText.b, 0.30)
                        Label {
                            visible: modelData.color.length === 0
                            anchors.centerIn: parent
                            text: "∅"
                            font.pixelSize: 12
                        }
                    }
                    onClicked: {
                        if (composer) {
                            composer.accentColor = modelData.color.length > 0 ? modelData.color : "transparent"
                        }
                        stylePopup.close()
                        stylePopup.restoreFocus()
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: stylePopup.palette.windowText
            opacity: 0.12
        }

        Button {
            Layout.fillWidth: true
            implicitHeight: 28
            flat: true
            text: qsTr("Clear formatting")
            font.pixelSize: 12
            onClicked: {
                if (composer) {
                    composer.clearFormatting()
                }
                stylePopup.close()
                stylePopup.restoreFocus()
            }
        }
    }
}
