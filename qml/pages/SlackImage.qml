import QtQuick
import QtQuick.Controls
import "../components"

Page {
    id: page

    property var model
    property string teamId

    ProgressBar {
        opacity: image.progress < 1
        value: image.progress
        Behavior on opacity { NumberAnimation { duration: 250 } }
    }

    header: Label {
        text: model ? model.name : ""
    }

    Flickable {
        anchors.fill: parent
        contentHeight: column.height

        Column {
            id: column

            width: page.width

            AttachmentImage {
                id: image
                file: page.model
                teamId: page.teamId
                width: parent.width
                height: width * Math.max(1, file.original_size.height) / Math.max(1, file.original_size.width)
            }
        }
    }
}
