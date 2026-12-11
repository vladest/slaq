import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import ".."
import "../pages"
import "../components"

import com.iskrembilen 1.0

Drawer {
    dim: false
    id: filesSharesDialog

    y: Theme.paddingMedium
    bottomMargin: Theme.paddingMedium

    edge: Qt.RightEdge
    width: 0.5 * window.width
    height: window.height - Theme.paddingMedium
    property int currentPage: -1
    property int totalPages: -1
    readonly property string teamId: navigationState.teamId
    property User selfUser: null
    onTeamIdChanged: {
        close()
        listView.model = undefined
    }

    function fetchData() {
        if (!listView.model) return
        if (radioGroup.checkedButton === allFilesButton) {
            listView.model.retreiveFilesFor("", "")
        } else if (radioGroup.checkedButton === myFilesButton && selfUser) {
            listView.model.retreiveFilesFor("", selfUser.userId)
        } else if (radioGroup.checkedButton === channelFilesButton && navigationState.currentChannelId) {
            listView.model.retreiveFilesFor(navigationState.currentChannelId, "")
        }
    }

    onOpened: {
        selfUser = slackClient.selfUser(teamId)
        if (listView.model === undefined) {
            listView.model = slackClient.getFilesSharesModel(teamId)
            fetchData()
        }
    }

    property url downloadUrl
    function saveAttachment(file) {
        downloadUrl = file.url_private_download.toString() ? file.url_private_download : file.url_private
        progressBar.value = 0
        downloadManager.saveAttachment(Window.window, downloadUrl, file.name, file.title,
                                       file.mimetype, slackClient.teamToken(teamId))
    }

    Connections {
        target: downloadManager
        function onDownloaded(url, progress) {
            console.log("downloading", progress, url.toString(), filesSharesDialog.downloadUrl)
            if (url.toString() === filesSharesDialog.downloadUrl.toString()) {
                progressBar.value = progress
            }
        }
    }

    ButtonGroup {
        id: radioGroup
        onCheckedButtonChanged: {
            if (filesSharesDialog.opened) {
                fetchData()
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.paddingSmall
        spacing: Theme.paddingMedium

        RowLayout {
            Layout.fillWidth: true
            spacing: 0
            Button {
                id: allFilesButton
                Layout.fillWidth: true
                checkable: true
                ButtonGroup.group: radioGroup
                text: qsTr("All files")
            }
            Button {
                id: myFilesButton
                Layout.fillWidth: true
                checkable: true
                ButtonGroup.group: radioGroup
                checked: true
                text: qsTr("My files")
            }
            Button {
                id: channelFilesButton
                Layout.fillWidth: true
                checkable: true
                ButtonGroup.group: radioGroup
                text: qsTr("Channel files")
            }
        }

        ProgressBar {
            id: progressBar
            value: 0
            Layout.fillWidth: true
        }

        ListView {
            id: listView
            Layout.fillWidth: true
            Layout.fillHeight: true
            ScrollBar.vertical: ModernScrollBar {}
            verticalLayoutDirection: ListView.BottomToTop
            clip: true
            spacing: Theme.paddingSmall
            delegate: ItemDelegate {
                id: delegate
                padding: Theme.paddingTiny
                width: listView.width - listView.ScrollBar.vertical.width
                height: Theme.avatarSize
                property FileShare fileShare: model.FileShareObject
                hoverEnabled: true
                spacing: 0
                enabled: fileShare != null && fileShare != undefined
                visible: enabled

                contentItem: RowLayout {
                    height: delegate.availableHeight
                    width: delegate.availableWidth

                    Image {
                        sourceSize: Qt.size(delegate.availableHeight, delegate.availableHeight)
                        width: delegate.availableHeight
                        height: delegate.availableHeight
                        source: fileShare.thumb_64.toString().length > 0 ?
                                    "team://" + teamId + "/" + fileShare.thumb_64 :
                                    slackClient.resourceForFileType(fileShare.filetype, fileShare.name)
                        RoundButton {
                            id: downloadButton
                            hoverEnabled: true
                            visible: delegate.hovered
                            anchors.fill: parent
                            padding: 12
                            font.pixelSize: Theme.fontSizeLarge
                            text: "\u21E9"
                            onClicked: {
                                filesSharesDialog.saveAttachment(fileShare)
                            }
                        }
                    }

                    ColumnLayout {
                        height: parent.height
                        Layout.fillWidth: true

                        RowLayout {
                            Label {
                                wrapMode: Text.Wrap
                                Layout.fillWidth: !name.visible
                                text: fileShare.title
                            }
                            Label {
                                id: name
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                visible: fileShare.title !== fileShare.name
                                text: "[" + fileShare.name + "]."
                            }
                        }
                        RowLayout {
                            Label {
                                font.pixelSize: Theme.fontSizeSmall
                                text: qsTr("Created by")
                            }

                            Image {
                                source: fileShare.user.avatarUrl
                                sourceSize: Qt.size(delegate.availableHeight/2, delegate.availableHeight/2)
                            }
                            Label {
                                font.pixelSize: Theme.fontSizeSmall
                                text: "@" + fileShare.user.username
                                color: palette.link
                            }
                            Label {
                                font.pixelSize: Theme.fontSizeSmall
                                text: " at " + Qt.formatDateTime(fileShare.created, "dd MMM yyyy hh:mm")
                            }
                            Label {
                                wrapMode: Text.Wrap
                                text: qsTr("Size: ") + fileShare.size + qsTr(" bytes")
                            }
                        }
                    }
                    EmojiRoundButton {
                        id: trashButton
                        visible:  (selfUser != null && selfUser.userId === fileShare.user.userId)
                        text: "\uD83D\uDDD1"
                        font.pixelSize: Theme.fontSizeLarge
                        onClicked: {
                            slackClient.deleteFile(teamId, fileShare.id)
                        }
                    }
                }
            }
        }
    }
}
