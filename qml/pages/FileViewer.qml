import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs as QQDialogs
import QtCore

import ".."
import "../components"

Item {
    property var fileshare
    width: fvColumn.implicitWidth
    height: fvColumn.implicitHeight
    property real expandedImageWidth: msgListView

    QQDialogs.FileDialog {
        id: fileSaveDialog
        title: "Please choose file name"
        selectedFile: StandardPaths.writableLocation(StandardPaths.DownloadLocation) + "/" + SlackClient.sanitizeFilename(fileshare.name)
        currentFolder: StandardPaths.writableLocation(StandardPaths.DownloadLocation)
        fileMode: QQDialogs.FileDialog.SaveFile
        onAccepted: {
            progressBar.value = 0
            downloadManager.append(fileshare.url_private_download, selectedFile, SlackClient.teamToken(teamId))
        }
    }
    Connections {
        target: downloadManager
        function onDownloaded(url, progress) {
            if (url === fileshare.url_private_download) {
                progressBar.value = progress
            }
        }
    }

    Column {
        id: fvColumn
        anchors.margins: Theme.paddingMedium/2
        spacing: Theme.paddingMedium/2

        Label {
            text: fileshare.title
        }

        Loader {
            id: loader
            Component.onCompleted: {
                console.warn("mime type:", fileshare.mimetype)
                if (fileshare.mimetype.indexOf("video") !== -1) {
                    setSource("qrc:/qml/components/VideoFileViewer.qml",
                              { "previewThumb" :fileshare.thumb_video.toString().length > 0 ?
                                                    "team://" + teamId + "/" + fileshare.thumb_video :
                                                    "qrc:/icons/video-thumbnail.png",
                                  "videoUrl": fileshare.url_private_download})
                } else if (fileshare.mimetype.indexOf("image") !== -1) {
                    setSource("qrc:/qml/components/ImageFileViewer.qml")
                } else if (fileshare.mimetype.indexOf("text") !== -1) {
                    setSource("qrc:/qml/components/TextFileViewer.qml")
                } else {
                    console.warn("Unknown file type:", fileshare.mimetype)
                    setSource("qrc:/qml/components/UnknownFileViewer.qml")
                }
            }

            MouseArea {
                id: mouArea
                anchors.fill: parent
                hoverEnabled: true
                z: loader.item != null ? loader.item.z + 100 : 100 //workaround since for Text item
                onContainsMouseChanged: {
                    if (loader.item) {
                        loader.item.hovered(mouArea)
                    }
                }
                onClicked: {
                    if (loader.item) {
                        loader.item.clicked()
                    }
                }
            }
        }

        ProgressBar {
            id: progressBar
            value: 0
            width: loader.item != null ? loader.item.width : 0
        }
    }

    Control {
        id: overlayControls
        width: loader.item != null ? loader.item.width : 0
        height: 20
        hoverEnabled: true
        anchors {
            top: fvColumn.top
            left: fvColumn.left
            topMargin: Theme.paddingMedium/2
            leftMargin: Theme.paddingMedium/2
        }
        visible: mouArea.containsMouse || hovered
        Row {
            anchors.fill: parent
            anchors.margins: Theme.paddingMedium/2
            spacing: 5
            Button {
                text: "\u21E9"
                onClicked: fileSaveDialog.open()
            }
        }
    }
}
