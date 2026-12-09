import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ".."

Rectangle {
    id: youtubeCard
    property string youtubeId: ""
    property string videoTitle: ""
    property url watchUrl: youtubeId.length > 0 ? ("https://www.youtube.com/watch?v=" + youtubeId) : ""
    property url thumbUrl: youtubeId.length > 0 ? youtubeParser.thumbnailUrl(youtubeId) : ""
    property bool activeChannel: true

    radius: 8
    color: "#111111"
    clip: true

    property bool resolving: false
    property bool playingInline: false
    property string errorText: ""

    onActiveChannelChanged: {
        if (!activeChannel && playingInline) {
            stopInline()
        }
    }

    function startPlayback() {
        if (youtubeId.length === 0)
            return
        errorText = ""

        // Mode 1: Floating WebView player window
        if (settings.youtubePlaybackMode === 1) {
            youtubeParser.openWebPlayer(youtubeId, videoTitle)
            return
        }

        // Mode 0 (default): Inline QtMultimedia + yt-dlp
        if (youtubeParser.ytDlpAvailable) {
            resolving = true
            youtubeParser.requestVideoUrl(youtubeId)
        } else if (youtubeParser.webPlayerAvailable) {
            youtubeParser.openWebPlayer(youtubeId, videoTitle)
        } else {
            slackClient.openExternalUrl(watchUrl)
        }
    }

    function stopInline() {
        playingInline = false
        resolving = false
        youtubeLoader.sourceComponent = undefined
        youtubeLoader.source = ""
    }

    Image {
        anchors.fill: parent
        visible: !youtubeCard.playingInline
        asynchronous: true
        fillMode: Image.PreserveAspectCrop
        source: visible ? youtubeCard.thumbUrl : ""
    }

    Rectangle {
        anchors.fill: parent
        visible: !youtubeCard.playingInline
        color: cardMouseArea.containsMouse ? "#44000000" : "#30000000"
    }

    MouseArea {
        id: cardMouseArea
        anchors.fill: parent
        visible: !youtubeCard.playingInline && !youtubeCard.resolving && youtubeCard.errorText.length === 0
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: youtubeCard.startPlayback()
    }

    // Centered YouTube-style play button
    Rectangle {
        visible: !youtubeCard.playingInline && !youtubeCard.resolving && youtubeCard.errorText.length === 0
        anchors.centerIn: parent
        width: 64
        height: 44
        radius: 12
        color: cardMouseArea.containsMouse ? "#ff0000" : "#d9cc0000"

        Label {
            anchors.centerIn: parent
            anchors.horizontalCenterOffset: 2
            text: "▶"
            color: "#ffffff"
            font.pixelSize: 20
        }
    }

    // Top-right quick action buttons (Pop-out player & Open in browser)
    Row {
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: 8
        spacing: 6
        z: 2
        visible: !youtubeCard.playingInline && !youtubeCard.resolving

        Rectangle {
            visible: youtubeParser.webPlayerAvailable
            width: 30
            height: 26
            radius: 6
            color: popoutArea.containsMouse ? "#dd000000" : "#99000000"

            Label {
                anchors.centerIn: parent
                text: "⧉"
                color: "#ffffff"
                font.pixelSize: 13
            }
            MouseArea {
                id: popoutArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: youtubeParser.openWebPlayer(youtubeCard.youtubeId, youtubeCard.videoTitle)
            }
            ToolTip.visible: popoutArea.containsMouse
            ToolTip.delay: 400
            ToolTip.text: qsTr("Play in floating window")
        }

        Rectangle {
            width: 30
            height: 26
            radius: 6
            color: browserArea.containsMouse ? "#dd000000" : "#99000000"

            Label {
                anchors.centerIn: parent
                text: "↗"
                color: "#ffffff"
                font.pixelSize: 13
            }
            MouseArea {
                id: browserArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: slackClient.openExternalUrl(youtubeCard.watchUrl)
            }
            ToolTip.visible: browserArea.containsMouse
            ToolTip.delay: 400
            ToolTip.text: qsTr("Open on YouTube")
        }
    }

    // Bottom-left mode badge
    Rectangle {
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: 8
        visible: !youtubeCard.playingInline && !youtubeCard.resolving && youtubeCard.errorText.length === 0
        height: 22
        width: modeBadgeLabel.implicitWidth + 12
        radius: 4
        color: "#aa000000"

        Label {
            id: modeBadgeLabel
            anchors.centerIn: parent
            color: "#f0f0f0"
            font.pixelSize: 11
            text: settings.youtubePlaybackMode === 1
                  ? qsTr("YouTube · Floating Player")
                  : qsTr("YouTube")
        }
    }

    // Resolving overlay (BusyIndicator only runs while visible)
    Rectangle {
        anchors.fill: parent
        visible: youtubeCard.resolving
        color: "#b0000000"

        ColumnLayout {
            anchors.centerIn: parent
            spacing: 8

            BusyIndicator {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: 36
                Layout.preferredHeight: 36
                visible: youtubeCard.resolving
                running: visible
            }

            Label {
                Layout.alignment: Qt.AlignHCenter
                color: "#ffffff"
                font.pixelSize: 12
                text: qsTr("Loading video stream...")
            }
        }
    }

    // Error fallback overlay
    Rectangle {
        anchors.fill: parent
        visible: youtubeCard.errorText.length > 0 && !youtubeCard.playingInline
        color: "#dd141414"

        ColumnLayout {
            anchors.centerIn: parent
            width: parent.width - Theme.paddingLarge * 2
            spacing: 8

            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                color: "#ffffff"
                font.pixelSize: 12
                text: youtubeCard.errorText
            }

            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                spacing: 8

                Button {
                    visible: youtubeParser.webPlayerAvailable
                    text: qsTr("Open in Player Window")
                    onClicked: {
                        youtubeCard.errorText = ""
                        youtubeParser.openWebPlayer(youtubeCard.youtubeId, youtubeCard.videoTitle)
                    }
                }

                Button {
                    text: qsTr("Open in Browser")
                    onClicked: {
                        youtubeCard.errorText = ""
                        slackClient.openExternalUrl(youtubeCard.watchUrl)
                    }
                }
            }
        }
    }

    Connections {
        target: youtubeParser
        enabled: youtubeCard.youtubeId.length > 0
        function onUrlParsed(videoId, playUrl) {
            if (videoId === youtubeCard.youtubeId && youtubeCard.resolving) {
                youtubeCard.resolving = false
                youtubeCard.errorText = ""
                youtubeCard.playingInline = true
                youtubeLoader.setSource("qrc:/qml/components/VideoFileViewer.qml", {
                                            "directPlay": true,
                                            "adjustThumbSize": false,
                                            "autoPlay": true,
                                            "previewThumb": youtubeCard.thumbUrl,
                                            "videoUrl": playUrl,
                                            "youtubeId": youtubeCard.youtubeId,
                                            "videoTitle": youtubeCard.videoTitle,
                                            "externalUrl": youtubeCard.watchUrl
                                        })
            }
        }
        function onUrlError(videoId, errorMessage) {
            if (videoId === youtubeCard.youtubeId && youtubeCard.resolving) {
                youtubeCard.resolving = false
                youtubeCard.errorText = errorMessage
            }
        }
    }

    Loader {
        id: youtubeLoader
        anchors.fill: parent
        visible: youtubeCard.playingInline
        active: youtubeCard.playingInline && youtubeCard.activeChannel
        onLoaded: {
            if (item && item.closeRequested) {
                item.closeRequested.connect(youtubeCard.stopInline)
            }
        }
    }
}
