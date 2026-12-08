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

    property var slackClient: null
    property alias pageStack: pageStack
    property alias chatSelect: chatSelect
    property alias loaderIndicator: loaderIndicator
    property string teamId: ""
    property string teamName: ""
    property string currentChannelId: pageStack.item != null && pageStack.item.channel != undefined ? pageStack.item.channel.id : ""
    property string previousChannelId
    property bool loadingData: false
    property int swipeIndex

    onSlackClientChanged: {
        if (slackClient !== null) {
            console.log("starting test login for team", teamRoot.teamId, teamRoot.teamName)
            loadingData = true
            SlackClient.testLogin(teamRoot.teamId)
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
            SlackClient.deleteMessage(teamId, channelId, slackts)
        }
    }

    Connections {
        target: SlackClient
        function onInitSuccess(teamId) {
            if (teamRoot.teamId == teamId) {
                var _lastChannelId = SlackClient.lastChannel(teamRoot.teamId);
                console.log("loading page. adding channel component:", _lastChannelId, teamRoot.teamId)
                if (_lastChannelId && _lastChannelId.length > 0) {
                    var channel = SlackClient.getChannel(teamRoot.teamId, _lastChannelId);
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
            if (teamRoot.teamId == teamId) {
                var _chat = SlackClient.getChannel(teamRoot.teamId, channelId);
                pageStack.loadChannel(_chat)
            }
        }
        function onChannelLeft(teamId, channelId) {
            if (teamRoot.teamId == teamId) {
                var _chat = SlackClient.getGeneralChannel(teamRoot.teamId);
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
