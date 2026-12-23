import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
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
        function onChannelOpenRequested(teamId, channel) {
            if (teamId === teamRoot.workspaceId)
                pageStack.loadChannel(channel)
        }
        function onMessageJumpRequested(teamId, channel, messageTs, threadTs) {
            if (teamId === teamRoot.workspaceId)
                pageStack.loadChannelAndJump(channel, messageTs, threadTs)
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

    SplitView {
        id: conversationSplit
        anchors.fill: parent
        readonly property int handleWidth: 8
        readonly property real paneSpace: Math.max(0, width - handleWidth)
        onResizingChanged: {
            if (!resizing) {
                settings.channelListWidth = Math.round(channelsList.width)
                // Dragging assigns a preferred width. Follow the shared setting again.
                channelsList.SplitView.preferredWidth = Qt.binding(() => settings.channelListWidth)
            }
        }

        handle: Item {
            id: divider
            implicitWidth: conversationSplit.handleWidth
            Rectangle {
                anchors.centerIn: parent
                height: parent.height
                width: divider.SplitHandle.hovered || divider.SplitHandle.pressed ? 3 : 1
                color: divider.SplitHandle.hovered || divider.SplitHandle.pressed
                       ? teamRoot.palette.highlight : Theme.divider(teamRoot.palette)
            }
        }
        ChannelList {
            id: channelsList
            SplitView.minimumWidth: Math.min(160, conversationSplit.paneSpace / 2)
            SplitView.preferredWidth: settings.channelListWidth
            SplitView.maximumWidth: conversationSplit.paneSpace - pageStack.SplitView.minimumWidth
        }

        Loader {
            id: pageStack
            SplitView.fillWidth: true
            SplitView.minimumWidth: Math.min(320, conversationSplit.paneSpace / 2)
            active: false
            asynchronous: true
            sourceComponent: Channel {}
            property Chat _channel: null
            property string _pendingJumpTs: ""
            property string _pendingJumpThreadTs: ""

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

            function loadChannelAndJump(channel, messageTs, threadTs) {
                if (!channel) {
                    console.warn("Passed NULL channel for jump")
                    return
                }
                if (_channel && _channel.id === channel.id && pageStack.item != null) {
                    pageStack.item.jumpToMessage(messageTs, threadTs)
                    return
                }
                navigationState.selectChannel(teamRoot.workspaceId, channel.id)
                _channel = channel
                if (pageStack.item != null) {
                    pageStack.item.prepareJump(messageTs, threadTs)
                    pageStack.item.channel = _channel
                } else {
                    _pendingJumpTs = messageTs
                    _pendingJumpThreadTs = threadTs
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
                if (_pendingJumpTs.length > 0) {
                    item.prepareJump(_pendingJumpTs, _pendingJumpThreadTs)
                    _pendingJumpTs = ""
                    _pendingJumpThreadTs = ""
                }
                item.channel = _channel
                console.timeEnd("switching_channel")
                console.log("Loaded", item.channel.name)
            }
        }
    }
}
