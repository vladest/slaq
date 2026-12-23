import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Controls.Material
import com.iskrembilen 1.0
import ".."
import "../components"

ListView {
    id: msgListView

    clip: true

    spacing: Theme.paddingSmall
    verticalLayoutDirection: ListView.BottomToTop

    signal loadCompleted()
    signal loadStarted()
    property alias atBottom: msgListView.atYEnd

    property bool appActive: Qt.application.state === Qt.ApplicationActive
    property bool inputEnabled: false
    property bool isReplies: false
    property var latestRead
    property var messageInput
    property string unreadDividerTs: ""
    property bool markedReadInSession: false
    property int firstUnreadIndex: -1
    property Item selectingRow: null
    property string pendingJumpTs: ""
    property string pendingJumpThreadTs: ""
    property bool jumpFetchRequested: false
    property string highlightedTs: ""

    interactive: selectingRow === null

    property int lastCount: 0

    Timer {
        id: highlightClearTimer
        interval: 2800
        repeat: false
        onTriggered: msgListView.highlightedTs = ""
    }

    function prepareJump(messageTs, threadTs) {
        pendingJumpTs = messageTs || ""
        pendingJumpThreadTs = threadTs || ""
        jumpFetchRequested = false
    }

    function jumpToMessage(messageTs, threadTs) {
        prepareJump(messageTs, threadTs)
        tryCompleteJump()
    }

    function jumpToReply(replyTs) {
        if (!replyTs || replyTs.length === 0)
            return
        pendingJumpTs = replyTs
        pendingJumpThreadTs = ""
        jumpFetchRequested = true // replies are fetched by createThread()
        tryCompleteJump()
    }

    function tryCompleteJump() {
        if (pendingJumpTs.length === 0 || model == null)
            return
        if (isReplies) {
            const replyRow = model.rowForTimestamp(pendingJumpTs)
            if (replyRow >= 0) {
                const targetTs = pendingJumpTs
                pendingJumpTs = ""
                jumpFetchRequested = false
                highlightedTs = targetTs
                highlightClearTimer.restart()
                positionViewAtIndex(replyRow, ListView.Center)
                Qt.callLater(function() {
                    if (msgListView.model) {
                        const refreshed = msgListView.model.rowForTimestamp(targetTs)
                        if (refreshed >= 0) {
                            msgListView.positionViewAtIndex(refreshed, ListView.Center)
                        }
                    }
                })
            }
            return
        }
        if (channelRoot.channel == null)
            return
        const isThreadReply = pendingJumpThreadTs.length > 0 && pendingJumpThreadTs !== pendingJumpTs
        const lookupTs = isThreadReply ? pendingJumpThreadTs : pendingJumpTs
        const row = model.rowForTimestamp(lookupTs)
        if (row >= 0) {
            const targetRow = row
            const targetReplyTs = isThreadReply ? pendingJumpTs : ""
            const replyThreadTs = isThreadReply ? pendingJumpThreadTs : ""
            pendingJumpTs = ""
            pendingJumpThreadTs = ""
            jumpFetchRequested = false
            highlightedTs = lookupTs
            highlightClearTimer.restart()
            positionViewAtIndex(targetRow, ListView.Center)
            Qt.callLater(function() {
                if (msgListView.model) {
                    const refreshedRow = msgListView.model.rowForTimestamp(lookupTs)
                    if (refreshedRow >= 0) {
                        msgListView.positionViewAtIndex(refreshedRow, ListView.Center)
                        if (replyThreadTs.length > 0) {
                            channelRoot.openReplies(msgListView.model, refreshedRow, {
                                "ThreadTs": replyThreadTs,
                                "SlackTimestamp": replyThreadTs
                            }, targetReplyTs)
                        }
                    }
                }
            })
        } else if (!jumpFetchRequested) {
            jumpFetchRequested = true
            slackClient.loadMessagesAround(teamRoot.workspaceId, channelRoot.channel.id, lookupTs)
        }
    }

    function enterSelectionMode(rowItem) {
        if (!rowItem)
            return
        selectingRow = rowItem
    }

    function exitSelectionMode() {
        if (selectingRow !== null) {
            selectingRow = null
        }
        if (actions.visible) {
            actions.close()
        }
    }

    function updateFirstUnreadIndex() {
        if (isReplies || model == null || unreadDividerTs.length === 0) {
            firstUnreadIndex = -1
            return
        }
        firstUnreadIndex = model.firstUnreadRow(unreadDividerTs)
    }

    function forceMarkLatest() {
        if (atBottom && channelRoot != null && channelRoot.channel != null && teamRoot != null) {
            console.log("mark latest", count, channelRoot.channel.name, atBottom)
            currentIndex = 0
            markedReadInSession = true
            slackClient.markChannel(teamRoot.workspaceId, channelRoot.channel.type, channelRoot.channel.id)
        }
    }

    Component.onDestruction: {
        if (readTimer.running) {
            readTimer.stop()
            forceMarkLatest()
        }

        console.log("msg view destruction")
    }

    Connections {
        target: navigationState
        function onTeamChanged() {
            msgListView.exitSelectionMode()
            if (readTimer.running) {
                readTimer.stop()
                forceMarkLatest()
            }
        }
    }

    Connections {
        target: msgListView.messageInput
        enabled: msgListView.selectingRow !== null && !!msgListView.messageInput
        function onActiveFocusChanged() {
            if (msgListView.messageInput && msgListView.messageInput.activeFocus) {
                msgListView.exitSelectionMode()
            }
        }
    }

    Shortcut {
        sequence: "Escape"
        enabled: msgListView.selectingRow !== null
        onActivated: msgListView.exitSelectionMode()
    }

    // Clicking anywhere in the list outside the active message exits selection mode back to swipe-scroll
    TapHandler {
        enabled: msgListView.selectingRow !== null
        onPressedChanged: {
            if (!pressed || !msgListView.selectingRow)
                return
            const pt = point.position
            const inRow = msgListView.mapToItem(msgListView.selectingRow, pt.x, pt.y)
            const insideRow = inRow.x >= 0 && inRow.y >= 0
                              && inRow.x <= msgListView.selectingRow.width
                              && inRow.y <= msgListView.selectingRow.height
            const insideBar = actions.visible
                              && pt.x >= actions.x && pt.y >= actions.y
                              && pt.x <= actions.x + actions.width
                              && pt.y <= actions.y + actions.height
            if (!insideRow && !insideBar) {
                msgListView.exitSelectionMode()
            }
        }
    }

    onAppActiveChanged: {
        markLatest()
    }

    function markLatest() {
        readTimer.restart()
    }

    function doMarkLatest() {
        if (channelRoot.channel == null || !settings.markAsReadImmediately)
            return
        if (appActive && teamRoot.workspaceId === navigationState.teamId
                && navigationState.currentChannelId === channelRoot.channel.id
                && count > 0) {
            forceMarkLatest()
        } else {
            if (count != lastCount) {
                positionViewAtIndex(currentIndex, ListView.Beginning)
                lastCount = count
                //console.log("position", currentIndex, atBottom, msgListView.atYBeginning)
            }
        }
    }

    function loadMessages() {
        if (channelRoot.channel == null)
            return
        console.log("load messages start", channelRoot.channel.name, teamRoot.workspaceId, channelRoot.channel.type)
        markedReadInSession = false
        unreadDividerTs = channelRoot.channel.lastReadTs
        msgListView.model = teamRoot.teamClient.currentChatsModel().messages(channelRoot.channel.id)
        inputEnabled = true
        updateFirstUnreadIndex()
        slackClient.loadMessages(teamRoot.workspaceId, channelRoot.channel.id)
        tryCompleteJump()
    }

    Connections {
        target: channelRoot.channel
        enabled: !isReplies && channelRoot.channel != null
        function onLastReadTsChanged() {
            if (channelRoot.channel == null)
                return
            var ts = channelRoot.channel.lastReadTs
            if (ts.length === 0)
                return
            if ((unreadDividerTs.length === 0 && !markedReadInSession) || firstUnreadIndex < 0) {
                unreadDividerTs = ts
                updateFirstUnreadIndex()
            }
        }
    }

    ScrollBar.vertical: ModernScrollBar {
        id: sbar
        policy: ScrollBar.AsNeeded
        minimumSize: 0.08
    }

    RoundButton {
        id: jumpToBottomBtn
        z: 10
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.rightMargin: sbar.width + Theme.paddingMedium
        anchors.bottomMargin: Theme.paddingMedium
        width: 36
        height: 36
        padding: 0
        text: "↓"
        font.pixelSize: 18
        font.bold: true
        visible: !atBottom
        ToolTip.visible: hovered
        ToolTip.delay: 400
        ToolTip.text: qsTr("Jump to latest messages")
        onClicked: {
            msgListView.positionViewAtIndex(0, ListView.Beginning)
            markLatest()
        }
    }

    Timer {
        id: readTimer
        interval: 3000
        triggeredOnStart: false
        running: false
        repeat: false
        onTriggered: {
            doMarkLatest()
        }
    }

    Connections {
        target: slackClient
        enabled: !isReplies
        function onLoadMessagesSuccess(teamId, channelId) {
            if (teamId === teamRoot.workspaceId && channelRoot.channel != null && channelId === channelRoot.channel.id) {
                console.log("load messages success", channelRoot.channel.name, teamId, teamRoot.workspaceId)
                msgListView.model = teamRoot.teamClient.currentChatsModel().messages(channelId)
                inputEnabled = true
                updateFirstUnreadIndex()
                tryCompleteJump()
                loadCompleted()
                markLatest()
            }
        }
        function onLoadMessagesFail(teamId) {
            if (teamId === teamRoot.workspaceId) {
                console.warn("Load messages fail")
                loadCompleted()
            }
        }
    }

    MessageActionBar { id: actions }
    onMovementStarted: if (!selectingRow) actions.close()
    onModelChanged: exitSelectionMode()

    delegate: MessageListItem {
        actionBar: actions
        width: msgListView.width - msgListView.ScrollBar.vertical.width - Theme.paddingSmall
        isReplies: msgListView.isReplies
        messageInput: msgListView.messageInput
        firstUnreadIndex: msgListView.firstUnreadIndex
        highlighted: msgListView.highlightedTs.length > 0 && model.SlackTimestamp === msgListView.highlightedTs
    }

    section {
        property: "DateString"
        criteria: ViewSection.FullString
        labelPositioning: ViewSection.CurrentLabelAtStart
        delegate: RowLayout {
            width: msgListView.width - msgListView.ScrollBar.vertical.width
            spacing: 10
            Rectangle { Layout.leftMargin: 12; Layout.fillWidth: true; implicitHeight: 1; color: Theme.divider(window.palette) }
            Label { text: section; font.pixelSize: 12; font.weight: Font.Medium; topPadding: 4; bottomPadding: 4 }
            Rectangle { Layout.rightMargin: 12; Layout.fillWidth: true; implicitHeight: 1; color: Theme.divider(window.palette) }
        }
    }

    onCountChanged: {
        updateFirstUnreadIndex()
        tryCompleteJump()
        if (atBottom && count > 0) {
            markLatest()
        }
    }

    onMovementEnded: {
        if (atBottom) {
            markLatest()
        }
    }
}
