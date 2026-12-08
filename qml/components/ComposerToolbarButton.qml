import QtQuick
import QtQuick.Controls

AbstractButton {
    id: control

    property bool active: false
    property string tooltipText: ""
    property bool circular: false
    property int iconSize: 15
    property bool boldLabel: false
    property bool italicLabel: false
    property bool underlineLabel: false
    property bool strikeoutLabel: false
    property color customTextColor: "transparent"

    implicitWidth: circular ? 28 : 28
    implicitHeight: 28
    padding: 0
    hoverEnabled: true
    focusPolicy: Qt.NoFocus

    ToolTip.visible: hovered && tooltipText.length > 0
    ToolTip.delay: 450
    ToolTip.text: tooltipText

    HoverHandler {
        cursorShape: control.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
    }

    background: Rectangle {
        radius: control.circular ? width / 2 : 5
        color: {
            if (!control.enabled) {
                return "transparent"
            }
            if (control.active) {
                return Qt.rgba(0.114, 0.608, 0.820, control.hovered ? 0.30 : 0.22)
            }
            if (control.down) {
                return Qt.rgba(control.palette.windowText.r, control.palette.windowText.g, control.palette.windowText.b, 0.16)
            }
            if (control.hovered) {
                return Qt.rgba(control.palette.windowText.r, control.palette.windowText.g, control.palette.windowText.b, 0.11)
            }
            return control.circular
                   ? Qt.rgba(control.palette.windowText.r, control.palette.windowText.g, control.palette.windowText.b, 0.09)
                   : "transparent"
        }
        border.width: control.active ? 1 : 0
        border.color: Qt.rgba(0.114, 0.608, 0.820, 0.55)
    }

    contentItem: Label {
        text: control.text
        font.pixelSize: control.iconSize
        font.bold: control.boldLabel
        font.italic: control.italicLabel
        font.underline: control.underlineLabel
        font.strikeout: control.strikeoutLabel
        color: control.customTextColor.a > 0
               ? control.customTextColor
               : (control.active ? "#1d9bd1" : control.palette.windowText)
        opacity: !control.enabled ? 0.35 : (control.active || control.hovered ? 1.0 : 0.78)
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
}
