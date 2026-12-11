import QtQuick
import QtQuick.Effects

Item {
    id: root
    property alias source: photo.source
    property real radius: 7
    property string name: ""
    Rectangle {
        anchors.fill: parent
        radius: root.radius
        visible: photo.status !== Image.Ready && root.name.length > 0
        color: "#39414c"
        Text {
            anchors.centerIn: parent
            text: root.name.trim().charAt(0).toUpperCase()
            font.bold: true
            font.pixelSize: Math.round(root.height * 0.45)
            color: "white"
        }
    }
    Image {
        id: photo
        anchors.fill: parent
        sourceSize: Qt.size(root.width, root.height)
        fillMode: Image.PreserveAspectCrop
        opacity: status === Image.Ready ? 1 : 0
        layer.enabled: GraphicsInfo.api !== GraphicsInfo.Software
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: mask
        }
    }
    Rectangle {
        id: mask
        anchors.fill: parent
        radius: root.radius
        layer.enabled: true
        visible: false
    }
}
