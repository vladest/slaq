import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import com.iskrembilen 1.0

import "."
import ".."

import "../dialogs"
import "../cover"

Page {
    id: teamRoot

    required property var teamClient
    required property string workspaceId
    property alias pageStack: pageStack
    property alias chatSelect: chatSelect
    property alias loaderIndicator: loaderIndicator
    property bool loadingData: false

    Component.onCompleted: {
        if (teamClient !== null) {
            console.log("starting test login for team", teamRoot.workspaceId, teamRoot.title)
            loadingData = true
            slackClient.testLogin(teamRoot.workspaceId)
        }
    }

    function setCurrentTeam() {
        if (pageStack.item != null && pageStack.item.setChannelActive) {
            pageStack.item.setChannelActive()
        }
    }

    function deleteMessage(channelId, slackts) {
        deleteMessageDialog.channelId = channelId
        deleteMessageDialog.slackts = slackts
        deleteMessageDialog.open()
    }
    ChatSelect {
        id: chatSelect
    }

    MessageDialog {
        id: deleteMessageDialog
        property string channelId: ""
        property date ts
        property string slackts
        buttons: MessageDialog.Yes | MessageDialog.Cancel
        text: qsTr("You going to delete message. Are you sure?")
        onAccepted: {
            slackClient.deleteMessage(teamRoot.workspaceId, channelId, slackts)
        }
    }

    Connections {
        target: slackClient
        function onInitSuccess(teamId) {
            if (teamRoot.workspaceId == teamId) {
                var _lastChannelId = navigationState.channelForTeam(teamRoot.workspaceId) || slackClient.lastChannel(teamRoot.workspaceId);
                console.log("loading page. adding channel component:", _lastChannelId, teamRoot.workspaceId)
                if (_lastChannelId && _lastChannelId.length > 0) {
                    var channel = slackClient.getChannel(teamRoot.workspaceId, _lastChannelId);
                    pageStack.loadChannel(channel)
                }
                loadingData = false
            }
        }

        function onTestLoginFail(teamId) {
            //TODO: inform main to open login dialog
            //pageStack.push(Qt.resolvedUrl("pages/LoginPage.qml"))
        }
        function onChannelJoined(teamId, channelId) {
            if (teamRoot.workspaceId == teamId) {
                var _chat = slackClient.getChannel(teamRoot.workspaceId, channelId);
                pageStack.loadChannel(_chat)
            }
        }
        function onChannelLeft(teamId, channelId) {
            if (teamRoot.workspaceId == teamId) {
                var _chat = slackClient.getGeneralChannel(teamRoot.workspaceId);
                pageStack.loadChannel(_chat)
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: Theme.paddingMedium
        ChannelList {
            id: channelsList
            Layout.fillHeight: true
            Layout.minimumWidth: 200
        }

        Loader {
            id: pageStack
            Layout.fillHeight: true
            Layout.fillWidth: true
            active: false
            asynchronous: true
            sourceComponent: Channel {}
            property Chat _channel: null

            function loadChannel(channel) {
                if (!channel) {
                    console.warn("Passed NULL channel")
                    return
                }

                if (_channel && _channel.id === channel.id && pageStack.item != null) {
                    return
                }

                console.warn("channel loader start for", channel.name)
                navigationState.selectChannel(teamRoot.workspaceId, channel.id)
                _channel = channel
                if (pageStack.item != null) {
                    pageStack.item.channel = _channel
                } else {
                    pageStack.active = true
                }
            }

            BusyIndicator {
                id: loaderIndicator
                visible: teamRoot.visible && (pageStack.status !== Loader.Ready || teamRoot.loadingData)
                running: visible
                anchors.centerIn: parent
            }
            onLoaded: {
                //console.log("loaded", item.objectName)
                item.channel = _channel
                console.timeEnd("switching_channel")
                console.log("Loaded", item.channel.name)
            }
        }
    }
}
