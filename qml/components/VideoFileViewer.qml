import QtQuick
import QtMultimedia
import QtQuick.Controls
import QtQuick.Layouts
import ".."
Item {
    id: videoItem
    property url previewThumb
    property url videoUrl
    // set if playbacks from Slack servers, which requires extra headers
    property bool directPlay: false
    property bool adjustThumbSize: true
    Image {
        id: thumbVideoImage
        anchors.fill: parent
        asynchronous: true
        fillMode: Image.PreserveAspectFit
        source: previewThumb
        visible: video.playbackState === MediaPlayer.StoppedState && previewThumb.toString().length > 0
        onStatusChanged: {
            if (status === Image.Ready && videoItem.adjustThumbSize) {
                videoItem.width = sourceSize.width - Theme.paddingLarge * 4  > 360 ?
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
                video.source = "file://"+fileName
                playButton.enabled = true
            }
        }
    }

    MediaPlayer {
        id: video
        audioOutput: AudioOutput {}
        videoOutput: voutput
        onPositionChanged: {
            if (!slider.pressed) {
                slider.value = position
            }
        }
        onDurationChanged: {
            console.log("duration", duration)
            if (duration > 0) {
                slider.enabled = true
                slider.to = duration
            } else {
                slider.enabled = false
            }
        }
        onErrorOccurred: function(error, errorString) {
            console.error("error for " + source + " : " + error + " (" + errorString + ") playback state: " + playbackState)
            if (error === MediaPlayer.ResourceError) {
                errorDialog.showError("Media player", "Error playing video. Please, download the video and play locally")
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.paddingMedium/2
        VideoOutput {
            id: voutput
            Layout.fillHeight: true
            Layout.fillWidth: true
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 5
            Slider {
                id: slider
                Layout.fillWidth: true
                from: 0
                onMoved: video.position = value
            }

            Button {
                id: playButton
                enabled: videoUrl.toString().length > 0
                text: video.playbackState === MediaPlayer.PlayingState ? "▯▯" : "▷"
                onClicked: videoItem.clicked()
            }
        }
    }

    function clicked() {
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
