import QtQuick
import QtQuick.Controls

import ".."
import "../components"

Item {
    id: fileViewer
    property var fileshare
    readonly property bool isVideo: !!fileshare && (fileshare.mimetype.startsWith("video/") || /^(mp4|mov|webm|m4v|mkv|avi)$/i.test(fileshare.filetype))
    width: fvColumn.implicitWidth
    height: fvColumn.implicitHeight
    property real expandedImageWidth: 440

    property url downloadUrl
    function saveAttachment(file) {
        downloadUrl = file.url_private_download.toString() ? file.url_private_download : file.url_private
        progressBar.value = 0
        downloadManager.saveAttachment(Window.window, downloadUrl, file.name, file.title,
                                       file.mimetype, slackClient.teamToken(teamRoot.workspaceId))
    }

    Connections {
        target: downloadManager
        function onDownloaded(url, progress) {
            if (url.toString() === fileViewer.downloadUrl.toString()) {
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
            sourceComponent: !fileshare ? null : fileViewer.isVideo ? videoView
                             : (fileshare.isHeifImage || fileshare.mimetype.startsWith("image/")) ? imageView
                             : fileshare.mimetype.startsWith("text/") ? textView : otherView
            Component {
                id: videoView
                VideoFileViewer {
                    width: Math.max(1, Math.min(360, expandedImageWidth - 80))
                    height: Math.round(width * 9 / 16)
                    adjustThumbSize: false
                    previewThumb: fileshare.thumb_video.toString() ? "team://" + teamRoot.workspaceId + "/" + fileshare.thumb_video : "qrc:/icons/video-thumbnail.png"
                    videoUrl: fileshare.url_private_download.toString() ? fileshare.url_private_download : fileshare.url_private
                }
            }
            Component { id: imageView; ImageFileViewer {} }
            Component { id: textView; TextFileViewer {} }
            Component { id: otherView; UnknownFileViewer {} }

            MouseArea {
                id: mouArea
                enabled: !fileViewer.isVideo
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

    HoverHandler { id: fileHover }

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
        visible: fileHover.hovered || hovered
        Row {
            anchors.fill: parent
            anchors.margins: Theme.paddingMedium/2
            spacing: 5
            Button {
                text: "\u21E9"
                onClicked: fileViewer.saveAttachment(fileshare)
            }
        }
    }
}
