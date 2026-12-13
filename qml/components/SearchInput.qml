import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import ".."

Basic.TextField {
    id: field
    implicitWidth: 200
    implicitHeight: 38
    readonly property int outlineTop: 7
    readonly property bool hasQuery: length > 0 || preeditText.length > 0
    property real floatProgress: hasQuery ? 1 : 0
    Behavior on floatProgress { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }

    leftPadding: 32
    rightPadding: clearButton.visible ? clearButton.width + 4 : 10
    topPadding: outlineTop
    bottomPadding: 0
    verticalAlignment: TextInput.AlignVCenter
    selectByMouse: true
    font.pixelSize: 14
    placeholderTextColor: "transparent"
    Accessible.name: placeholderText

    Keys.onEscapePressed: function(event) {
        event.accepted = length > 0
        if (event.accepted) clear()
    }

    background: Canvas {
        id: outline
        readonly property color stroke: field.activeFocus ? field.palette.highlight : Theme.divider(field.palette)
        readonly property real gapWidth: prompt.y <= field.outlineTop + 1 && prompt.text.length
                                         ? prompt.width + 6 : 0
        readonly property real gapX: prompt.x - 3
        onStrokeChanged: requestPaint()
        onGapWidthChanged: requestPaint()
        onGapXChanged: requestPaint()
        onPaint: {
            const p = getContext("2d")
            p.reset()
            p.strokeStyle = stroke
            p.lineWidth = 1
            p.beginPath()
            p.roundedRect(0.5, field.outlineTop + 0.5, width - 1, height - field.outlineTop - 1, 6, 6)
            p.stroke()
            if (gapWidth > 0) p.clearRect(gapX, field.outlineTop, gapWidth, 2)
        }
    }

    ToolButton {
        x: 2
        y: field.outlineTop
        width: 28
        height: field.height - y
        padding: 0
        focusPolicy: Qt.NoFocus
        Accessible.name: qsTr("Search")
        contentItem: Item {
            SidebarIcon {
                anchors.centerIn: parent
                width: 14
                height: 14
                symbol: "search"
                stroke: Theme.muted(field.palette)
            }
        }
        onClicked: {
            field.forceActiveFocus()
            if (field.text.trim().length) field.accepted()
        }
    }

    Text {
        id: prompt
        x: field.leftPadding + (12 - field.leftPadding) * field.floatProgress
        y: (field.outlineTop + (field.height - field.outlineTop) / 2) * (1 - field.floatProgress)
           + field.outlineTop * field.floatProgress - height / 2
        width: Math.min(implicitWidth, Math.max(0, field.width - x - field.rightPadding))
        text: field.placeholderText
        textFormat: Text.PlainText
        elide: Text.ElideRight
        font.family: field.font.family
        font.pixelSize: Math.max(10, field.font.pixelSize * (1 - 0.2 * field.floatProgress))
        color: field.hasQuery && field.activeFocus ? field.palette.highlight : Theme.muted(field.palette)
        Accessible.ignored: true
    }

    ToolButton {
        id: clearButton
        anchors.right: parent.right
        anchors.rightMargin: 2
        y: field.outlineTop
        width: 28
        height: field.height - y
        padding: 0
        visible: field.length > 0
        text: "×"
        font.pixelSize: 18
        Accessible.name: qsTr("Clear search")
        onClicked: {
            field.clear()
            field.forceActiveFocus()
        }
    }
}
