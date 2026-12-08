import QtQuick
import QtQuick.Controls

import ".."

Dialog {
    id: dialog

    property string name
    property string question: qsTr("Are you sure you wish to leave ") + name + "?"
    standardButtons: Dialog.Ok | Dialog.Cancel

    x: (window.width - dialog.width)/2
    y: (window.height - dialog.height)/2
    title: qsTr("Group leave")

    modal: true
    contentItem: Rectangle {
        implicitWidth: label.implicitWidth
        implicitHeight: label.implicitHeight
        color: palette.base
        Label {
            id: label
            text: question
        }
    }
}
