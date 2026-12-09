import QtCore
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import QtQuick.Controls.Material
import QtQuick.Controls.Universal

import Qt.labs.platform as Platform
import com.iskrembilen 1.0
import "."
import "pages"
import "dialogs"
import "components"

ApplicationWindow {
    id: window
    // Keep palette-based custom delegates in step with the selected controls theme.
    palette.window: Material.theme === Material.Dark ? "#1e1f22" : "#ffffff"
    readonly property color foregroundColor: Material.theme === Material.Dark ? "#ffffff" : "#202124"
    palette.windowText: foregroundColor
    palette.text: foregroundColor
    palette.buttonText: foregroundColor
    palette.base: Material.theme === Material.Dark ? "#232529" : "#ffffff"
    property bool appSuspended: Qt.application.state === Qt.ApplicationSuspended
    visible: !appSuspended
    width: Screen.desktopAvailableWidth
    height: Screen.desktopAvailableHeight

    onPaletteChanged: {
        console.log("on palette changed")
    }

    property alias teamsSwipe: teamsSwipe
    property alias emojiSelector: emojiSelector
    property alias settings: settings
    property alias textViewer: textViewer
    property alias fileSend: fileSend
    property alias userDialog: userDialog
    property alias errorDialog: errorDialog
    property alias dndDialog: dndDialog
    property alias filesSharesList: filesSharesList
    property alias editMessageDialog: editMessageDialog

    property int totalUnreadChannelMessages: 0
    property int totalUnreadIMMessages: 0
    property bool completed: false

    readonly property bool isMobile: Qt.platform.os === "android" ||
                                     Qt.platform.os === "ios" ||
                                     Qt.platform.os === "winrt"

    function recalcUnread() {
        var total = 0
        var totalIm = 0
        for (let i = 0; i < tabBar.contentChildren.length; i++) {
            const tabItem = tabBar.contentChildren[i]
            total += tabItem.unreadChannelMessages
            totalIm += tabItem.unreadIMMessages
        }
        window.totalUnreadChannelMessages = total
        window.totalUnreadIMMessages = totalIm
    }

    Action {
        shortcut: "Ctrl+D"
        onTriggered: {
            console.log("ctrl-d")
            SlackClient.dumpChannel(teamsSwipe.currentItem.item.teamId, teamsSwipe.currentItem.item.currentChannelId);
        }
    }

    Platform.SystemTrayIcon {
        id: trayIcon
        visible: available
        icon.source: window.totalUnreadChannelMessages > 0 && window.totalUnreadIMMessages > 0 ?
                         "qrc:/icons/slaq_ch_im.png" :
                         (window.totalUnreadChannelMessages > 0 ?
                              "qrc:/icons/slaq_ch.png" :
                              (window.totalUnreadIMMessages > 0 ?
                                   "qrc:/icons/slaq_im.png" :
                                   "qrc:/icons/slaq.png"))

        onActivated: {
            if (window.visible) {
                window.hide()
            } else {
                window.showNormal()
                window.raise()
                window.requestActivate()
            }
        }
    }

    Settings {
        id: settings
        property string style
        property alias width: window.width
        property alias height: window.height
        property int theme: Material.Dark
        property bool loadOnlyLastTeam: true
        property bool unloadViewOnTeamSwitch: false
        property bool desktopNotificationsEnabled: true
        property int notificationDelaySeconds: 3
        property bool cacheSlackImages: true
        // 0 = Inline player (QtMultimedia + yt-dlp), 1 = Floating WebView player
        property int youtubePlaybackMode: 0
    }

    DesktopNotifications {
        id: notifications
        enabled: Qt.platform.os === "linux" && settings.desktopNotificationsEnabled
        delaySeconds: settings.notificationDelaySeconds
        viewedConversation: {
            const team = teamsSwipe.currentItem ? teamsSwipe.currentItem.item : null
            return window.active && window.visible && team && team.currentChannelId
                    ? [team.teamId, team.currentChannelId] : []
        }
    }

    property alias leaveDialog: leaveDialog
    property alias archiveDialog: archiveDialog

    GroupLeaveDialog {
        id: archiveDialog
        property string channelId
        property string teamId
        question: qsTr("Are you sure you wish to archive channel ") + name + "?"
        title: qsTr("Channel archive")
        onAccepted: {
            SlackClient.archiveChannel(teamId, channelId)
        }
    }

    GroupLeaveDialog {
        id: leaveDialog
        property string channelId
        property string teamId
        onAccepted: {
            SlackClient.closeChat(teamId, channelId)
        }
    }

    ErrorMessageDialog { id: errorDialog }
    UserDialog { id: userDialog }
    SettingsDialog { id: settingsDialog }
    LoginDialog { id: loginDialog }
    AboutDialog { id: aboutDialog }
    DndDialog { id: dndDialog }
    EditMessageDialog { id: editMessageDialog }

    color: palette.window

    EmojiSelector  {
        id: emojiSelector
    }

    SearchResultsList {
        id: searchResultsList
    }

    FilesSharesList {
        id: filesSharesList
    }

    TextViewer {
        id: textViewer
    }

    FileSendDialog {
        id: fileSend
    }

    MentionProfileCard { id: mentionProfileCard }

    ToolTip {
        id: msgToolTip
        parent: teamsSwipe
    }

    Connections {
        target: SlackClient
        function onDesktopNotification(teamId, channelId, title, body) {
            notifications.enqueue(teamId, channelId, title, body)
        }
        function onTeamLeft(teamId) {
            notifications.forgetTeam(teamId)
            teamsSwipe.indexToLoad = 0
        }
    }

    header: ToolBar {
        id: toolbar
        RowLayout {
            anchors.fill: parent
            spacing: 0
            ToolButton {
                Layout.leftMargin: Theme.headerSize/3
                background: Rectangle {
                    anchors.centerIn: parent
                    color: SlackClient.isOnline ? "green" : "red"
                    implicitHeight: Theme.headerSize/3
                    implicitWidth: Theme.headerSize/3
                    radius: implicitWidth/2
                }

                onClicked: connectionPanel.open()
            }
            ToolSeparator {}

            RowLayout {
                TabBar {
                    id: tabBar
                    spacing: 2

                    onCurrentIndexChanged: {
                        console.warn("tab bar current index", tabBar.currentIndex, tbRepeater.count)
                        if (currentIndex >= tbRepeater.count &&
                                (teamsSwipe.indexToLoad >= 0 &&
                                 teamsSwipe.indexToLoad < tbRepeater.count)) { //workaround for weird bug in TabBar
                            tabBar.setCurrentIndex(teamsSwipe.indexToLoad)
                        }
                    }

                    background: Rectangle {
                        color: "transparent"
                    }

                    Repeater {
                        id: tbRepeater
                        model: teamsModel
                        TabButton {
                            id: tabButton
                            hoverEnabled: true
                            ToolTip.delay: 200
                            ToolTip.text: model.name
                            ToolTip.visible: hovered
                            padding: 1
                            property int unreadChannelMessages: 0
                            property int unreadIMMessages: 0
                            background: Item {
                                implicitHeight: Theme.headerSize
                                implicitWidth: Theme.headerSize
                            }
                            contentItem: Item {
                                implicitHeight: Theme.headerSize
                                implicitWidth: Theme.headerSize
                                Image {
                                    anchors.centerIn: parent
                                    width: Theme.headerSize - 2
                                    height: Theme.headerSize - 2
                                    source: model.icons.length > 1 && model.icons[1].length > 0 ? "image://emoji/slack/" + model.icons[1] : ""
                                    smooth: true
                                }
                                Rectangle {
                                    color: "green"
                                    visible: unreadChannelMessages > 0
                                    width: Theme.headerSize / 2
                                    height: Theme.headerSize / 2
                                    radius: width/2
                                    anchors.top: parent.top
                                    anchors.right: parent.right
                                    Text {
                                        color: "white"
                                        anchors.centerIn: parent
                                        text: unreadChannelMessages
                                    }
                                }
                                Rectangle {
                                    color: "red"
                                    visible: unreadIMMessages > 0
                                    width: Theme.headerSize / 2
                                    height: Theme.headerSize / 2
                                    radius: width/2
                                    anchors.bottom: parent.bottom
                                    anchors.right: parent.right
                                    Text {
                                        color: "white"
                                        anchors.centerIn: parent
                                        text: unreadIMMessages
                                    }
                                }
                            }
                            onClicked: {
                                console.time("team_switching")
                                SlackClient.lastTeam = model.teamId
                                console.log("set last team", SlackClient.lastTeam)
                                teamsSwipe.indexToLoad = index
                            }
                            Connections {
                                target: SlackClient
                                function onChannelCountersUpdated(teamId, channelId, unreadMessages, unreadPersonalMessages) {
                                    if (teamId === model.teamId) {
                                        //unread_messages
                                        var totalIm = 0;
                                        if (unreadMessages >= 0) {
                                            var total = SlackClient.getTotalUnread(teamId, ChatsModel.Channel, false)
                                            totalIm = SlackClient.getTotalUnread(teamId, ChatsModel.Group, false)
                                            totalIm += SlackClient.getTotalUnread(teamId, ChatsModel.Conversation, false)
                                            totalIm += SlackClient.getTotalUnread(teamId, ChatsModel.MultiUserConversation, false)
                                            tabButton.unreadChannelMessages = total

                                        } else {
                                            // the chat is not yet initialized, so we only know that there is new message
                                            tabButton.unreadChannelMessages++
                                        }
                                        if (unreadPersonalMessages >= 0) {
                                            totalIm += SlackClient.getTotalUnread(teamId, ChatsModel.Channel, true)
                                        }
                                        tabButton.unreadIMMessages = totalIm

                                        window.recalcUnread()
                                    }
                                }
                            }

                            onPressAndHold: teamMenu.open();
                            Menu {
                                id: teamMenu
                                MenuItem {
                                    text: qsTr("Leave")
                                    onTriggered: {
                                        SlackClient.leaveTeam(model.teamId)
                                    }
                                }
                            }
                        }
                    }
                }

                ToolButton {
                    text: "➕"
                    font.family: ImagesCache.emojiFontFamily
                    font.pixelSize: 20
                    onClicked: {
                        loginDialog.open()
                    }
                }
            }
            ToolSeparator {}

            Item { Layout.fillWidth: true; Layout.preferredWidth: 0 }
            Rectangle {
                id: searchBox
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                Layout.preferredWidth: 520
                Layout.maximumWidth: 520
                Layout.alignment: Qt.AlignVCenter
                Layout.leftMargin: 4
                Layout.rightMargin: 4
                radius: 6
                color: searchInput.activeFocus
                       ? Qt.rgba(window.palette.windowText.r, window.palette.windowText.g, window.palette.windowText.b, 0.12)
                       : Qt.rgba(window.palette.windowText.r, window.palette.windowText.g, window.palette.windowText.b, 0.08)
                border.width: 1
                border.color: searchInput.activeFocus
                              ? "#1d9bd1"
                              : Qt.rgba(window.palette.windowText.r, window.palette.windowText.g, window.palette.windowText.b, 0.18)

                Behavior on color { ColorAnimation { duration: 120 } }
                Behavior on border.color { ColorAnimation { duration: 120 } }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 6
                    spacing: 6

                    ToolButton {
                        id: doSearchButton
                        padding: 0
                        Layout.preferredWidth: 24
                        Layout.preferredHeight: 24
                        Accessible.name: qsTr("Search messages")
                        contentItem: Item {
                            SidebarIcon { anchors.centerIn: parent; symbol: "search"; stroke: Theme.muted(window.palette) }
                        }
                        onClicked: {
                            if (teamsSwipe.currentItem && teamsSwipe.currentItem.item && searchInput.text.trim().length > 0) {
                                SlackClient.searchMessages(teamsSwipe.currentItem.item.teamId, searchInput.text)
                            } else {
                                searchInput.forceActiveFocus()
                            }
                        }
                    }

                    TextField {
                        id: searchInput
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        placeholderText: qsTr("Search...")
                        verticalAlignment: TextInput.AlignVCenter
                        leftPadding: 0
                        rightPadding: 0
                        topPadding: 0
                        bottomPadding: 0
                        selectByMouse: true
                        background: Item {}
                        onAccepted: {
                            if (teamsSwipe.currentItem && teamsSwipe.currentItem.item && searchInput.text.trim().length > 0) {
                                SlackClient.searchMessages(teamsSwipe.currentItem.item.teamId, searchInput.text)
                            }
                        }
                    }

                    ToolButton {
                        id: closeButton
                        padding: 0
                        Layout.preferredWidth: 24
                        Layout.preferredHeight: 24
                        Layout.alignment: Qt.AlignVCenter
                        text: "✕"
                        font.pixelSize: 13
                        visible: searchInput.text !== ""
                        onClicked: {
                            searchInput.text = ""
                            searchInput.forceActiveFocus()
                        }
                    }
                }
            }

            Item { Layout.fillWidth: true; Layout.preferredWidth: 0 }

            ToolButton {
                id: burgerMenuButton
                Layout.preferredWidth: 38
                Layout.preferredHeight: 38
                Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                padding: 0
                hoverEnabled: true
                ToolTip.visible: hovered
                ToolTip.delay: 400
                ToolTip.text: qsTr("Menu")
                onClicked: menu.open()

                contentItem: Item {
                    Column {
                        anchors.centerIn: parent
                        spacing: 4
                        Repeater {
                            model: 3
                            Rectangle {
                                width: 18
                                height: 2
                                radius: 1
                                color: burgerMenuButton.palette.windowText
                                opacity: burgerMenuButton.hovered ? 1.0 : 0.82
                            }
                        }
                    }
                }

                Menu {
                    id: menu

                    MenuItem {
                        text: qsTr("About")
                        onClicked: {
                            aboutDialog.open()
                        }
                    }
                    MenuItem {
                        text: qsTr("Settings")
                        onClicked: {
                            settingsDialog.open()
                        }
                    }
                    MenuItem {
                        text: qsTr("Quit")
                        onClicked: {
                            Qt.quit()
                        }
                    }
                }
            }
        }
    }

    function switchTeam() {
        //make sure we will not switch before settings are readed out
        if (teamsSwipe.currentIndex < 0 ||  completed == false || teamsSwipe.currentIndex >= repeater.count) {
            console.warn("Invalid current index", teamsSwipe.currentIndex)

            return;
        }

        var ciItem = repeater.itemAt(teamsSwipe.currentIndex)
        if (settings.unloadViewOnTeamSwitch === false) {
            ciItem.active = true
        } else {
            for (var i = 0; i < repeater.count; i++) {
                if (i == teamsSwipe.currentIndex) {
                    ciItem.active = true
                } else {
                    repeater.itemAt(i).active = false
                }
            }
        }
    }

    Component.onCompleted: {
        completed = true
        tabBar.setCurrentIndex(teamsSwipe.indexToLoad)
        if (settings.theme === 0) {
            Material.theme = Material.Light
            Universal.theme = Universal.Light
        } else {
            Material.theme = Material.Dark
            Universal.theme = Universal.Dark
        }
        Material.accent = Material.Teal

//        Material.theme: settings.theme == 0 ? Material.Light : Material.Dark
//        Universal.theme: settings.theme == 0 ? Universal.Light : Universal.Dark

        console.log("palette", window.palette, window.palette.windowText, Material.theme, Material.primaryTextColor)
    }

    SwipeView {
        id: teamsSwipe
        anchors.fill: parent
        interactive: false
        currentIndex: -1
        property int indexToLoad: -1
        onIndexToLoadChanged: {
            console.warn("index to load", indexToLoad)
            teamsSwipe.setCurrentIndex(indexToLoad)
            tabBar.setCurrentIndex(indexToLoad)

        }

        onCurrentIndexChanged: {
            console.warn("teamsSwipe current index", teamsSwipe.currentIndex)
            switchTeam()
        }

        Repeater {
            id: repeater
            model: teamsModel
            onCountChanged: {
                console.log("count: " + count)
                if (count === 0 && SlackClient.lastTeam === "") {
                    loginDialog.open()
                }
            }

            Loader {
                id: teamloader
                active: false
                asynchronous: true
                property string teamId: model.teamId
                sourceComponent: Team {
                    slackClient: SlackClient.slackClient(model.teamId)
                    teamId: model.teamId
                    teamName: model.name
                    swipeIndex: teamloader.SwipeView.index
                }
                SwipeView.onIsCurrentItemChanged: {
                    if (SwipeView.isCurrentItem && item !== null) {
                        item.setCurrentTeam()
                        console.timeEnd("team_switching")
                    }
                }
                Component.onCompleted: {
                    if (model.teamId === SlackClient.lastTeam) {
                        teamsSwipe.indexToLoad = index
                        teamloader.active = true
                    }
                    if (settings.loadOnlyLastTeam === false && settings.unloadViewOnTeamSwitch === false) {
                        teamloader.active = true
                    }
                }
            }
        }
    }

    ConnectionPanel { id: connectionPanel; }
}
