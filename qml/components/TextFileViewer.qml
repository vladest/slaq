import QtQuick
import QtQuick.Controls

Item {
    width: textEdit.width
    height: textEdit.height

    function hovered(mouseArea) {}
    function clicked() {
        textViewer.showText(fileshare.url_private_download, fileshare.name, fileshare.username, teamRoot.workspaceId)
    }

    Label {
        id: textEdit
        width: paintedWidth
        height: paintedHeight
        text: fileshare.preview !== "" ? fileshare.preview : qsTr("Preview not available")
        wrapMode: Text.WordWrap
        textFormat: Text.PlainText
        renderType: Text.QtRendering
    }
}

