import QtQuick
import QtMultimedia
import QtQuick.Controls
import QtQuick.Layouts
import ".."

Item {
    id: videoItem
    property url previewThumb
    property url videoUrl
    // set if playbacks do not require Slack auth headers
    property bool directPlay: false
    property bool adjustThumbSize: true
    property bool autoPlay: false
    property string youtubeId: ""
    property string videoTitle: ""
    property url externalUrl
    property bool muted: false
    property string inlineError: ""

    signal closeRequested()

    function formatTime(ms) {
        if (!ms || ms < 0)
            return "0:00"
        var totalSecs = Math.floor(ms / 1000)
        var hrs = Math.floor(totalSecs / 3600)
        var mins = Math.floor((totalSecs % 3600) / 60)
        var secs = totalSecs % 60
        var secStr = secs < 10 ? "0" + secs : "" + secs
        if (hrs > 0) {
            const minStr = mins < 10 ? "0" + mins : "" + mins
            return hrs + ":" + minStr + ":" + secStr
        }
        return mins + ":" + secStr
    }

    Rectangle {
        anchors.fill: parent
        color: "#000000"
    }

    Image {
        id: thumbVideoImage
        anchors.fill: parent
        asynchronous: true
        fillMode: Image.PreserveAspectFit
        source: previewThumb
        visible: video.playbackState === MediaPlayer.StoppedState && previewThumb.toString().length > 0
        onStatusChanged: {
            if (status === Image.Ready && videoItem.adjustThumbSize) {
                videoItem.width = sourceSize.width - Theme.paddingLarge * 4 > 360 ?
                            360 : sourceSize.width
                videoItem.height = width / (sourceSize.width / sourceSize.height)
            }
        }
    }

    Connections {
        target: downloadManager
        function onFinished(url, fileName, error) {
            if (url === videoUrl) {
                console.log("set temp source", url, fileName)
                video.source = "file://" + fileName
                playButton.enabled = true
            }
        }
    }

    MediaPlayer {
        id: video
        audioOutput: AudioOutput {
            muted: videoItem.muted
        }
        videoOutput: voutput
        onPositionChanged: function(position) {
            if (!slider.pressed) {
                slider.value = position
            }
        }
        onDurationChanged: function(duration) {
            if (duration > 0) {
                slider.enabled = true
                slider.to = duration
            } else {
                slider.enabled = false
            }
        }
        onErrorOccurred: function(error, errorString) {
            console.error("error for " + source + " : " + error + " (" + errorString + ") playback state: " + playbackState)
            if (videoItem.youtubeId.length > 0) {
                videoItem.inlineError = errorString.length > 0 ? errorString : qsTr("Playback error")
            } else if (error === MediaPlayer.ResourceError) {
                errorDialog.showError("Media player", "Error playing video. Please, download the video and play locally")
            }
        }
    }

    VideoOutput {
        id: voutput
        anchors.fill: parent
    }

    MouseArea {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: controlBar.top
        cursorShape: Qt.PointingHandCursor
        onClicked: videoItem.clicked()
    }

    BusyIndicator {
        anchors.centerIn: parent
        width: 40
        height: 40
        visible: videoItem.inlineError.length === 0
                 && (video.mediaStatus === MediaPlayer.LoadingMedia
                     || video.mediaStatus === MediaPlayer.BufferingMedia)
        running: visible
    }

    Rectangle {
        anchors.fill: parent
        color: "#d9121212"
        visible: videoItem.inlineError.length > 0

        ColumnLayout {
            anchors.centerIn: parent
            width: parent.width - Theme.paddingLarge * 2
            spacing: Theme.paddingSmall

            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                color: "#ffffff"
                text: qsTr("Inline playback failed: %1").arg(videoItem.inlineError)
            }

            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                spacing: Theme.paddingSmall

                Button {
                    visible: videoItem.youtubeId.length > 0 && youtubeParser.webPlayerAvailable
                    text: qsTr("Open in Player Window")
                    onClicked: {
                        video.stop()
                        youtubeParser.openWebPlayer(videoItem.youtubeId, videoItem.videoTitle)
                        videoItem.closeRequested()
                    }
                }

                Button {
                    visible: videoItem.externalUrl.toString().length > 0
                    text: qsTr("Open in Browser")
                    onClicked: {
                        video.stop()
                        SlackClient.openExternalUrl(videoItem.externalUrl)
                        videoItem.closeRequested()
                    }
                }
            }
        }
    }

    Rectangle {
        id: controlBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 40
        color: "#cc111111"

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 6
            anchors.rightMargin: 6
            spacing: 6

            ToolButton {
                id: playButton
                enabled: videoUrl.toString().length > 0
                implicitWidth: 32
                implicitHeight: 32
                padding: 0
                text: video.playbackState === MediaPlayer.PlayingState ? "⏸" : "▶"
                contentItem: Label {
                    text: playButton.text
                    color: "#ffffff"
                    font.pixelSize: 14
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: videoItem.clicked()
            }

            Label {
                color: "#e0e0e0"
                font.pixelSize: 11
                text: videoItem.formatTime(video.position) + " / " + videoItem.formatTime(video.duration)
            }

            Slider {
                id: slider
                Layout.fillWidth: true
                from: 0
                enabled: false
                onMoved: video.position = value
            }

            ToolButton {
                id: muteButton
                implicitWidth: 30
                implicitHeight: 30
                padding: 0
                text: videoItem.muted ? "🔇" : "🔊"
                ToolTip.visible: hovered
                ToolTip.delay: 400
                ToolTip.text: videoItem.muted ? qsTr("Unmute") : qsTr("Mute")
                contentItem: Label {
                    text: muteButton.text
                    color: "#ffffff"
                    font.pixelSize: 13
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: videoItem.muted = !videoItem.muted
            }

            ToolButton {
                id: popoutButton
                visible: videoItem.youtubeId.length > 0 && youtubeParser.webPlayerAvailable
                implicitWidth: 30
                implicitHeight: 30
                padding: 0
                text: "⧉"
                ToolTip.visible: hovered
                ToolTip.delay: 400
                ToolTip.text: qsTr("Open in floating player window")
                contentItem: Label {
                    text: popoutButton.text
                    color: "#ffffff"
                    font.pixelSize: 14
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    video.stop()
                    youtubeParser.openWebPlayer(videoItem.youtubeId, videoItem.videoTitle)
                    videoItem.closeRequested()
                }
            }

            ToolButton {
                id: externalButton
                visible: videoItem.externalUrl.toString().length > 0
                implicitWidth: 30
                implicitHeight: 30
                padding: 0
                text: "↗"
                ToolTip.visible: hovered
                ToolTip.delay: 400
                ToolTip.text: qsTr("Open in browser")
                contentItem: Label {
                    text: externalButton.text
                    color: "#ffffff"
                    font.pixelSize: 14
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    video.stop()
                    SlackClient.openExternalUrl(videoItem.externalUrl)
                }
            }
        }
    }

    Component.onCompleted: {
        if (autoPlay && videoUrl.toString().length > 0) {
            clicked()
        }
    }

    Component.onDestruction: {
        video.stop()
    }

    function clicked() {
        inlineError = ""
        if (video.playbackState !== MediaPlayer.PlayingState) {
            if (video.playbackState === MediaPlayer.StoppedState) {
                if (directPlay)
                    video.source = videoUrl
                else
                    SlackClient.setMediaSource(video, teamId, videoUrl)
            }
            video.play()
        } else {
            video.pause()
        }
    }
    function hovered(isHovered) {}
}
