import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Controls.Material
import QtQuick.Controls.Universal
import com.iskrembilen 1.0
import ".."
import "../components"

Popup {
    id: prefsDialog

    parent: Overlay.overlay
    anchors.centerIn: Overlay.overlay
    width: Math.min(820, Math.max(580, Math.round(window.width * 0.72)))
    height: Math.min(680, Math.max(460, Math.round(window.height * 0.78)))
    modal: true
    dim: true
    focus: true
    padding: 0
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    property string teamId: ""
    property string teamName: ""
    property User user: null
    property int activeSection: 1 // Default to Home (or Notifications = 0)
    property var slackPrefs: ({})
    property bool syncedFromSlack: false
    property bool loadingPrefs: false
    property var spellingSelection: []

    readonly property string workspaceDomain: teamId.length > 0 ? slackClient.teamDomain(teamId) : ""
    readonly property bool isAway: !!user && user.presence === User.Away
    readonly property bool isDnd: !!user && user.presence === User.Dnd

    readonly property var sections: [
        { key: "notifications", icon: "bell",  label: qsTr("Notifications") },
        { key: "home",          icon: "home",  label: qsTr("Home") },
        { key: "appearance",    icon: "brush", label: qsTr("Appearance") },
        { key: "messages",      icon: "chat",  label: qsTr("Messages & media") },
        { key: "language",      icon: "globe", label: qsTr("Language & region") },
        { key: "read",          icon: "check", label: qsTr("Mark as read") },
        { key: "privacy",       icon: "lock",  label: qsTr("Privacy & visibility") },
        { key: "advanced",      icon: "gear",  label: qsTr("Advanced") }
    ]

    function prefBool(key, fallback) {
        const val = slackPrefs[key]
        if (val === undefined || val === null) {
            return fallback
        }
        if (typeof val === "boolean") {
            return val
        }
        if (typeof val === "string") {
            return val === "true" || val === "1"
        }
        return !!val
    }

    function prefString(key, fallback) {
        const val = slackPrefs[key]
        if (val === undefined || val === null) {
            return fallback
        }
        return String(val)
    }

    function setSlackPref(key, value) {
        if (!teamId.length) {
            return
        }
        const updated = Object.assign({}, slackPrefs)
        updated[key] = value
        slackPrefs = updated
        slackClient.setUserPreference(teamId, key, value)
    }

    function applyTheme(themeIndex) {
        settings.theme = themeIndex
        if (themeIndex === 0) {
            window.Material.theme = Material.Light
            window.Universal.theme = Universal.Light
        } else {
            window.Material.theme = Material.Dark
            window.Universal.theme = Universal.Dark
        }
    }

    function openFor(workspaceId, workspaceName, profileUser, initialSection) {
        teamId = workspaceId || ""
        teamName = workspaceName || ""
        user = profileUser || null
        if (initialSection !== undefined) {
            activeSection = initialSection
        }
        spellingSelection = Array.from(spellChecker.selectedLanguages)
        spellChecker.refresh()
        slackPrefs = teamId.length > 0 ? (slackClient.userPreferences(teamId) || ({})) : ({})
        syncedFromSlack = false
        loadingPrefs = teamId.length > 0
        if (teamId.length > 0) {
            slackClient.requestUserPreferences(teamId)
        }
        open()
    }

    Connections {
        target: slackClient
        function onUserPreferencesChanged(tId, prefs, synced) {
            if (tId !== prefsDialog.teamId) {
                return
            }
            prefsDialog.slackPrefs = prefs || ({})
            prefsDialog.syncedFromSlack = synced
            prefsDialog.loadingPrefs = false
            if (prefs && prefs["time24"] !== undefined) {
                settings.use24HourClock = prefsDialog.prefBool("time24", settings.use24HourClock)
            }
            if (prefs && prefs["show_typing"] !== undefined) {
                settings.showTypingIndicators = prefsDialog.prefBool("show_typing", settings.showTypingIndicators)
            }
            if (prefs && prefs["mark_msgs_read_immediately"] !== undefined) {
                settings.markAsReadImmediately = prefsDialog.prefBool("mark_msgs_read_immediately", settings.markAsReadImmediately)
            }
        }
    }

    Connections {
        target: spellChecker
        function onLanguagesChanged() {
            prefsDialog.spellingSelection = Array.from(spellChecker.selectedLanguages)
        }
    }

    Connections {
        target: navigationState
        function onTeamChanged() {
            if (prefsDialog.opened) {
                prefsDialog.close()
            }
        }
    }

    background: Rectangle {
        radius: 10
        color: Theme.dark(prefsDialog.palette) ? "#1a1d21" : "#ffffff"
        border.width: 1
        border.color: Theme.cardBorder(prefsDialog.palette)
    }

    component NavIcon: Canvas {
        required property string iconName
        required property color strokeColor
        Layout.preferredWidth: 16
        Layout.preferredHeight: 16
        onIconNameChanged: requestPaint()
        onStrokeColorChanged: requestPaint()
        onPaint: {
            const p = getContext("2d")
            p.reset()
            p.scale(width / 20, height / 20)
            p.strokeStyle = strokeColor
            p.lineWidth = 1.6
            p.lineCap = "round"
            p.lineJoin = "round"
            p.beginPath()
            if (iconName === "bell") {
                p.moveTo(10, 3)
                p.arc(10, 8.5, 4.5, Math.PI, 0)
                p.lineTo(15.5, 14)
                p.lineTo(4.5, 14)
                p.lineTo(5.5, 8.5)
                p.moveTo(8.2, 16.2)
                p.arc(10, 16.2, 1.8, Math.PI, 0, true)
            } else if (iconName === "home") {
                p.moveTo(3, 10); p.lineTo(10, 3.5); p.lineTo(17, 10)
                p.moveTo(5.5, 8.5); p.lineTo(5.5, 16.5); p.lineTo(14.5, 16.5); p.lineTo(14.5, 8.5)
            } else if (iconName === "brush") {
                p.moveTo(15.5, 3.5); p.lineTo(16.5, 4.5); p.lineTo(8.5, 12.5); p.lineTo(7.5, 11.5); p.closePath()
                p.moveTo(7.5, 12.5); p.quadraticCurveTo(4.5, 13, 4, 16.5)
                p.quadraticCurveTo(7.5, 16.5, 8.5, 13.5)
            } else if (iconName === "chat") {
                p.roundedRect(3, 4, 14, 10, 3, 3)
                p.moveTo(7, 14); p.lineTo(5, 17); p.lineTo(10, 14)
                p.moveTo(6.5, 8); p.lineTo(13.5, 8)
                p.moveTo(6.5, 10.8); p.lineTo(11, 10.8)
            } else if (iconName === "globe") {
                p.arc(10, 10, 7, 0, Math.PI * 2)
                p.moveTo(3, 10); p.lineTo(17, 10)
                p.moveTo(10, 3); p.quadraticCurveTo(13.5, 10, 10, 17)
                p.moveTo(10, 3); p.quadraticCurveTo(6.5, 10, 10, 17)
            } else if (iconName === "check") {
                p.arc(10, 10, 7, 0, Math.PI * 2)
                p.moveTo(6.8, 10.2); p.lineTo(9.2, 12.6); p.lineTo(13.5, 7.6)
            } else if (iconName === "lock") {
                p.roundedRect(4.5, 9, 11, 8, 2, 2)
                p.moveTo(7, 9); p.lineTo(7, 6.5)
                p.arc(10, 6.5, 3, Math.PI, 0)
                p.lineTo(13, 9)
            } else if (iconName === "gear") {
                p.arc(10, 10, 3, 0, Math.PI * 2)
                p.moveTo(10, 3); p.lineTo(10, 5.2)
                p.moveTo(10, 14.8); p.lineTo(10, 17)
                p.moveTo(3, 10); p.lineTo(5.2, 10)
                p.moveTo(14.8, 10); p.lineTo(17, 10)
                p.moveTo(5.1, 5.1); p.lineTo(6.6, 6.6)
                p.moveTo(13.4, 13.4); p.lineTo(14.9, 14.9)
                p.moveTo(14.9, 5.1); p.lineTo(13.4, 6.6)
                p.moveTo(6.6, 13.4); p.lineTo(5.1, 14.9)
            }
            p.stroke()
        }
    }

    component SectionHeading: Label {
        Layout.fillWidth: true
        font.pixelSize: 15
        font.bold: true
        color: Theme.primary(prefsDialog.palette)
    }

    component SectionDivider: Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 1
        Layout.topMargin: 6
        Layout.bottomMargin: 6
        color: Theme.divider(prefsDialog.palette)
    }

    contentItem: ColumnLayout {
        spacing: 0

        // Header bar
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 58
            Layout.leftMargin: 22
            Layout.rightMargin: 14
            spacing: 10

            Label {
                text: qsTr("Preferences")
                font.pixelSize: 20
                font.bold: true
                color: Theme.primary(prefsDialog.palette)
            }

            Rectangle {
                visible: prefsDialog.teamName.length > 0
                radius: 10
                color: Theme.cardSurface(prefsDialog.palette)
                border.width: 1
                border.color: Theme.cardBorder(prefsDialog.palette)
                implicitWidth: wsRow.implicitWidth + 16
                implicitHeight: 22
                RowLayout {
                    id: wsRow
                    anchors.centerIn: parent
                    spacing: 6
                    Rectangle {
                        visible: prefsDialog.syncedFromSlack
                        Layout.preferredWidth: 7
                        Layout.preferredHeight: 7
                        radius: 4
                        color: "#2bac76"
                    }
                    Label {
                        text: prefsDialog.teamName
                        font.pixelSize: 11
                        color: Theme.muted(prefsDialog.palette)
                    }
                }
            }

            BusyIndicator {
                Layout.preferredWidth: 18
                Layout.preferredHeight: 18
                visible: prefsDialog.loadingPrefs
                running: prefsDialog.loadingPrefs && prefsDialog.opened
            }

            Item { Layout.fillWidth: true }

            ToolButton {
                text: "✕"
                font.pixelSize: 17
                focusPolicy: Qt.NoFocus
                Accessible.name: qsTr("Close preferences")
                onClicked: prefsDialog.close()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.divider(prefsDialog.palette)
        }

        // Main two-pane area
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // Left navigation sidebar
            Rectangle {
                Layout.preferredWidth: 218
                Layout.fillHeight: true
                color: Theme.dark(prefsDialog.palette) ? "#191c20" : "#f7f8fa"

                ScrollView {
                    anchors.fill: parent
                    anchors.margins: 10
                    clip: true
                    contentWidth: availableWidth
                    ScrollBar.vertical: ModernScrollBar {}

                    ColumnLayout {
                        width: parent.width
                        spacing: 3

                        Repeater {
                            model: prefsDialog.sections
                            delegate: Rectangle {
                                id: navItem
                                required property int index
                                required property var modelData
                                readonly property bool selected: prefsDialog.activeSection === index

                                Layout.fillWidth: true
                                Layout.preferredHeight: 34
                                radius: 6
                                color: selected
                                       ? "#1264a3"
                                       : (navHover.hovered ? Qt.alpha(prefsDialog.palette.windowText, 0.08) : "transparent")

                                HoverHandler { id: navHover }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: prefsDialog.activeSection = navItem.index
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 10
                                    spacing: 10

                                    NavIcon {
                                        iconName: navItem.modelData.icon
                                        strokeColor: navItem.selected ? "#ffffff" : Theme.muted(prefsDialog.palette)
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        text: navItem.modelData.label
                                        textFormat: Text.PlainText
                                        elide: Text.ElideRight
                                        font.pixelSize: 14
                                        font.weight: navItem.selected ? Font.Medium : Font.Normal
                                        color: navItem.selected ? "#ffffff" : Theme.primary(prefsDialog.palette)
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Rectangle {
                Layout.preferredWidth: 1
                Layout.fillHeight: true
                color: Theme.divider(prefsDialog.palette)
            }

            // Right content pane
            ScrollView {
                id: rightScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: availableWidth
                ScrollBar.vertical: ModernScrollBar {}

                StackLayout {
                    id: sectionStack
                    width: rightScroll.availableWidth
                    currentIndex: prefsDialog.activeSection

                    // 0: Notifications
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.margins: 22
                        spacing: 10

                        SectionHeading { text: qsTr("Desktop notifications") }

                        CheckBox {
                            visible: Qt.platform.os === "linux"
                            text: qsTr("Enable desktop notifications")
                            checked: settings.desktopNotificationsEnabled
                            onToggled: settings.desktopNotificationsEnabled = checked
                        }

                        RowLayout {
                            visible: Qt.platform.os === "linux"
                            enabled: settings.desktopNotificationsEnabled
                            spacing: 10
                            Label {
                                text: qsTr("Notification delay (seconds)")
                                font.pixelSize: 13
                                color: Theme.secondary(prefsDialog.palette)
                            }
                            SpinBox {
                                from: 0
                                to: 60
                                value: settings.notificationDelaySeconds
                                onValueModified: settings.notificationDelaySeconds = value
                            }
                        }

                        CheckBox {
                            text: qsTr("Notify me about all new messages")
                            checked: prefsDialog.prefBool("push_everything", true)
                            onToggled: prefsDialog.setSlackPref("push_everything", checked)
                        }

                        CheckBox {
                            text: qsTr("Notify me about direct messages and mentions")
                            checked: prefsDialog.prefBool("push_dm_alert", true)
                            onToggled: prefsDialog.setSlackPref("push_dm_alert", checked)
                        }

                        CheckBox {
                            text: qsTr("Mute all Slack notification sounds")
                            checked: prefsDialog.prefBool("mute_sounds", false)
                            onToggled: prefsDialog.setSlackPref("mute_sounds", checked)
                        }

                        SectionDivider {}

                        SectionHeading { text: qsTr("My keywords") }

                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: 13
                            color: Theme.muted(prefsDialog.palette)
                            text: qsTr("Get notified whenever someone uses these words or phrases (comma-separated).")
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            TextField {
                                id: keywordsField
                                Layout.fillWidth: true
                                placeholderText: qsTr("e.g. deploy, release, urgent")
                                text: prefsDialog.prefString("highlight_words", "")
                                font.pixelSize: 14
                                onAccepted: prefsDialog.setSlackPref("highlight_words", text.trim())
                            }

                            Button {
                                text: qsTr("Save")
                                enabled: keywordsField.text.trim() !== prefsDialog.prefString("highlight_words", "")
                                onClicked: prefsDialog.setSlackPref("highlight_words", keywordsField.text.trim())
                            }
                        }

                        SectionDivider {}

                        SectionHeading { text: qsTr("Notification schedule") }

                        CheckBox {
                            text: qsTr("Pause notifications on a daily schedule (Do Not Disturb)")
                            checked: prefsDialog.prefBool("dnd_enabled", false)
                            onToggled: prefsDialog.setSlackPref("dnd_enabled", checked)
                        }

                        RowLayout {
                            enabled: prefsDialog.prefBool("dnd_enabled", false)
                            spacing: 10

                            Label { text: qsTr("Quiet hours:"); font.pixelSize: 13; color: Theme.secondary(prefsDialog.palette) }
                            TextField {
                                id: dndStartField
                                Layout.preferredWidth: 82
                                placeholderText: "22:00"
                                text: prefsDialog.prefString("dnd_start_hour", "22:00")
                                onEditingFinished: prefsDialog.setSlackPref("dnd_start_hour", text.trim())
                            }
                            Label { text: qsTr("to"); font.pixelSize: 13; color: Theme.muted(prefsDialog.palette) }
                            TextField {
                                id: dndEndField
                                Layout.preferredWidth: 82
                                placeholderText: "08:00"
                                text: prefsDialog.prefString("dnd_end_hour", "08:00")
                                onEditingFinished: prefsDialog.setSlackPref("dnd_end_hour", text.trim())
                            }
                        }

                        RowLayout {
                            spacing: 10
                            Layout.topMargin: 4

                            Button {
                                text: prefsDialog.isDnd ? qsTr("Resume notifications now") : qsTr("Pause notifications…")
                                onClicked: {
                                    if (prefsDialog.isDnd) {
                                        slackClient.cancelDnD(prefsDialog.teamId)
                                    } else {
                                        dndDialog.user = prefsDialog.user
                                        dndDialog.teamId = prefsDialog.teamId
                                        dndDialog.isDnd = false
                                        dndDialog.open()
                                    }
                                }
                            }
                        }

                        Item { Layout.fillHeight: true }
                    }

                    // 1: Home / Sidebar (matches screenshot)
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.margins: 22
                        spacing: 10

                        SectionHeading { text: qsTr("Show activity") }

                        CheckBox {
                            text: qsTr("Show unread badges on workspace tabs and channels")
                            checked: settings.showUnreadActivityDot
                            onToggled: settings.showUnreadActivityDot = checked
                        }

                        SectionDivider {}

                        SectionHeading { text: qsTr("Always show in the sidebar:") }

                        CheckBox {
                            text: qsTr("Huddles")
                            checked: settings.showSidebarHuddles
                            onToggled: settings.showSidebarHuddles = checked
                        }

                        CheckBox {
                            text: qsTr("Starred conversations")
                            checked: settings.showSidebarStarred
                            onToggled: settings.showSidebarStarred = checked
                        }

                        CheckBox {
                            text: qsTr("Apps")
                            checked: settings.showSidebarApps
                            onToggled: settings.showSidebarApps = checked
                        }

                        SectionDivider {}

                        SectionHeading { text: qsTr("Filter conversations by:") }

                        RadioButton {
                            text: qsTr("All conversations")
                            checked: settings.sidebarFilterMode === 0
                            onClicked: {
                                settings.sidebarFilterMode = 0
                                prefsDialog.setSlackPref("sidebar_behavior", "")
                            }
                        }

                        RadioButton {
                            text: qsTr("Active only")
                            checked: settings.sidebarFilterMode === 1
                            onClicked: {
                                settings.sidebarFilterMode = 1
                                prefsDialog.setSlackPref("sidebar_behavior", "active")
                            }
                        }

                        RowLayout {
                            Layout.leftMargin: 28
                            enabled: settings.sidebarFilterMode === 1
                            spacing: 10

                            Label {
                                text: qsTr("Hide after days of inactivity:")
                                font.pixelSize: 13
                                color: Theme.secondary(prefsDialog.palette)
                            }
                            SpinBox {
                                from: 0
                                to: 3650
                                editable: true
                                value: settings.sidebarInactivityDays
                                onValueModified: settings.sidebarInactivityDays = value
                            }
                        }

                        RadioButton {
                            text: qsTr("Unreads only")
                            checked: settings.sidebarFilterMode === 2
                            onClicked: {
                                settings.sidebarFilterMode = 2
                                prefsDialog.setSlackPref("sidebar_behavior", "unreads")
                            }
                        }

                        SectionDivider {}

                        SectionHeading { text: qsTr("Sort unreads") }

                        ComboBox {
                            Layout.preferredWidth: 240
                            model: [qsTr("Newest first"), qsTr("Oldest first"), qsTr("Alphabetically")]
                            readonly property var sortValues: ["newest", "oldest", "alphabetical"]
                            currentIndex: {
                                const idx = sortValues.indexOf(prefsDialog.prefString("all_unreads_sort_order", "newest"))
                                return idx >= 0 ? idx : 0
                            }
                            onActivated: function(idx) {
                                prefsDialog.setSlackPref("all_unreads_sort_order", sortValues[idx])
                            }
                        }

                        Item { Layout.fillHeight: true }
                    }

                    // 2: Appearance
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.margins: 22
                        spacing: 12

                        SectionHeading { text: qsTr("Color mode") }

                        RowLayout {
                            spacing: 10

                            Repeater {
                                model: [
                                    { idx: 0, label: qsTr("Light"),  previewBg: "#ffffff", previewFg: "#202124" },
                                    { idx: 1, label: qsTr("Dark"),   previewBg: "#1e1f22", previewFg: "#ffffff" },
                                    { idx: 2, label: qsTr("System"), previewBg: "#2b2e35", previewFg: "#e4e8ed" }
                                ]
                                delegate: Rectangle {
                                    id: themeCard
                                    required property var modelData
                                    readonly property bool selected: settings.theme === modelData.idx
                                    Layout.preferredWidth: 112
                                    Layout.preferredHeight: 68
                                    radius: 8
                                    color: modelData.previewBg
                                    border.width: selected ? 2 : 1
                                    border.color: selected ? "#1264a3" : Theme.cardBorder(prefsDialog.palette)

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: prefsDialog.applyTheme(themeCard.modelData.idx)
                                    }

                                    Label {
                                        anchors.centerIn: parent
                                        text: themeCard.modelData.label
                                        font.pixelSize: 13
                                        font.weight: themeCard.selected ? Font.Bold : Font.Medium
                                        color: themeCard.modelData.previewFg
                                    }
                                }
                            }
                        }

                        SectionDivider {}

                        SectionHeading { text: qsTr("Time & names") }

                        CheckBox {
                            text: qsTr("Show times with 24-hour clock")
                            checked: settings.use24HourClock
                            onToggled: {
                                settings.use24HourClock = checked
                                prefsDialog.setSlackPref("time24", checked)
                            }
                        }

                        CheckBox {
                            text: qsTr("Display full names instead of display names")
                            checked: prefsDialog.prefBool("display_real_names_override", true)
                            onToggled: prefsDialog.setSlackPref("display_real_names_override", checked)
                        }

                        SectionDivider {}

                        SectionHeading { text: qsTr("Qt Quick Controls style") }

                        RowLayout {
                            spacing: 10
                            ComboBox {
                                id: styleCombo
                                Layout.preferredWidth: 220
                                model: availableStyles
                                currentIndex: Math.max(0, availableStyles.indexOf(settings.style))
                                onActivated: settings.style = currentText
                            }
                            Label {
                                font.pixelSize: 12
                                color: Theme.muted(prefsDialog.palette)
                                text: qsTr("Takes effect on restart")
                            }
                        }

                        Item { Layout.fillHeight: true }
                    }

                    // 3: Messages & media
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.margins: 22
                        spacing: 10

                        SectionHeading { text: qsTr("Inline media & links") }

                        CheckBox {
                            text: qsTr("Show images and files uploaded to Slack")
                            checked: prefsDialog.prefBool("expand_inline_imgs", true)
                            onToggled: prefsDialog.setSlackPref("expand_inline_imgs", checked)
                        }

                        CheckBox {
                            text: qsTr("Show previews of website links and attachments")
                            checked: prefsDialog.prefBool("expand_non_media_attachments", true)
                            onToggled: prefsDialog.setSlackPref("expand_non_media_attachments", checked)
                        }

                        CheckBox {
                            text: qsTr("Cache images from Slack locally")
                            checked: settings.cacheSlackImages
                            onToggled: settings.cacheSlackImages = checked
                        }

                        SectionDivider {}

                        SectionHeading { text: qsTr("YouTube playback") }

                        ComboBox {
                            Layout.fillWidth: true
                            Layout.maximumWidth: 380
                            model: [
                                qsTr("Inline in message (QtMultimedia + yt-dlp)"),
                                qsTr("Floating player window (WebView)")
                            ]
                            currentIndex: settings.youtubePlaybackMode === 1 ? 1 : 0
                            onActivated: function(idx) { settings.youtubePlaybackMode = idx }
                        }

                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: 12
                            color: Theme.muted(prefsDialog.palette)
                            text: (youtubeParser.ytDlpAvailable ? qsTr("yt-dlp ready") : qsTr("yt-dlp unavailable"))
                                  + " · "
                                  + (youtubeParser.webPlayerAvailable ? qsTr("WebView player ready") : qsTr("WebView player unavailable"))
                        }

                        SectionDivider {}

                        SectionHeading { text: qsTr("Typing & hover cards") }

                        CheckBox {
                            text: qsTr("Show typing indicators in channels and threads")
                            checked: settings.showTypingIndicators
                            onToggled: {
                                settings.showTypingIndicators = checked
                                prefsDialog.setSlackPref("show_typing", checked)
                            }
                        }

                        RowLayout {
                            spacing: 10
                            Label {
                                text: qsTr("Profile hover card delay (seconds):")
                                font.pixelSize: 13
                                color: Theme.secondary(prefsDialog.palette)
                            }
                            SpinBox {
                                from: 0
                                to: 60
                                editable: true
                                value: settings.profileHoverDelaySeconds
                                onValueModified: settings.profileHoverDelaySeconds = value
                            }
                        }

                        Item { Layout.fillHeight: true }
                    }

                    // 4: Language & region
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.margins: 22
                        spacing: 10

                        SectionHeading { text: qsTr("Region & timezone") }

                        Label {
                            Layout.fillWidth: true
                            font.pixelSize: 13
                            color: Theme.secondary(prefsDialog.palette)
                            text: qsTr("Timezone: %1").arg((prefsDialog.user && prefsDialog.user.profileDetails && prefsDialog.user.profileDetails.timezone)
                                                            ? prefsDialog.user.profileDetails.timezone
                                                            : qsTr("Automatic"))
                        }

                        Label {
                            Layout.fillWidth: true
                            visible: prefsDialog.prefString("locale", "").length > 0
                            font.pixelSize: 13
                            color: Theme.secondary(prefsDialog.palette)
                            text: qsTr("Slack locale: %1").arg(prefsDialog.prefString("locale", ""))
                        }

                        SectionDivider {}

                        SectionHeading { text: qsTr("Spellcheck") }

                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: 13
                            color: Theme.muted(prefsDialog.palette)
                            text: spellChecker.refreshing
                                  ? qsTr("Finding installed dictionaries…")
                                  : !spellChecker.available
                                    ? qsTr("Install Enchant 2 and a spelling dictionary to enable spellcheck.")
                                    : !spellChecker.languages.length
                                      ? qsTr("No Hunspell or Aspell dictionaries found.")
                                      : qsTr("Select dictionaries used for spelling suggestions:")
                        }

                        ListView {
                            id: spellList
                            Layout.fillWidth: true
                            Layout.preferredHeight: Math.min(contentHeight, 220)
                            clip: true
                            enabled: !spellChecker.refreshing
                            model: spellChecker.languages
                            ScrollBar.vertical: ModernScrollBar {}
                            delegate: CheckBox {
                                required property string modelData
                                width: spellList.width - 14
                                text: spellChecker.languageName(modelData)
                                checked: prefsDialog.spellingSelection.includes(modelData)
                                onClicked: {
                                    const tags = prefsDialog.spellingSelection
                                    const next = checked ? tags.concat([modelData])
                                                         : tags.filter(tag => tag !== modelData)
                                    prefsDialog.spellingSelection = next
                                    if (spellChecker.available && !spellChecker.refreshing) {
                                        spellChecker.selectedLanguages = next
                                    }
                                }
                            }
                        }

                        Item { Layout.fillHeight: true }
                    }

                    // 5: Mark as read
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.margins: 22
                        spacing: 10

                        SectionHeading { text: qsTr("When I view a channel:") }

                        CheckBox {
                            text: qsTr("Mark messages as read automatically when scrolled to the bottom")
                            checked: settings.markAsReadImmediately
                            onToggled: {
                                settings.markAsReadImmediately = checked
                                prefsDialog.setSlackPref("mark_msgs_read_immediately", checked)
                            }
                        }

                        SectionDivider {}

                        SectionHeading { text: qsTr("When opening a channel with unreads:") }

                        RadioButton {
                            text: qsTr("Start me where I left off, and mark the channel read")
                            checked: prefsDialog.prefBool("start_scroll_at_oldest", true)
                            onClicked: prefsDialog.setSlackPref("start_scroll_at_oldest", true)
                        }

                        RadioButton {
                            text: qsTr("Start me at the newest message")
                            checked: !prefsDialog.prefBool("start_scroll_at_oldest", true)
                            onClicked: prefsDialog.setSlackPref("start_scroll_at_oldest", false)
                        }

                        Item { Layout.fillHeight: true }
                    }

                    // 6: Privacy & visibility
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.margins: 22
                        spacing: 10

                        SectionHeading { text: qsTr("Availability") }

                        CheckBox {
                            text: qsTr("Set yourself as away")
                            checked: prefsDialog.isAway
                            onToggled: {
                                if (prefsDialog.isDnd) {
                                    slackClient.cancelDnD(prefsDialog.teamId)
                                }
                                slackClient.setPresence(prefsDialog.teamId, checked)
                            }
                        }

                        SectionDivider {}

                        SectionHeading { text: qsTr("Account & workspace") }

                        Label {
                            visible: !!prefsDialog.user && (prefsDialog.user.username || "").length > 0
                            font.pixelSize: 13
                            color: Theme.secondary(prefsDialog.palette)
                            text: qsTr("Username: @%1").arg(prefsDialog.user ? prefsDialog.user.username : "")
                        }

                        Label {
                            visible: !!prefsDialog.user && (prefsDialog.user.email || "").length > 0
                            font.pixelSize: 13
                            color: Theme.secondary(prefsDialog.palette)
                            text: qsTr("Email: %1").arg(prefsDialog.user ? prefsDialog.user.email : "")
                        }

                        Label {
                            visible: prefsDialog.workspaceDomain.length > 0
                            font.pixelSize: 13
                            color: Theme.secondary(prefsDialog.palette)
                            text: qsTr("Workspace: %1.slack.com").arg(prefsDialog.workspaceDomain)
                        }

                        Button {
                            visible: prefsDialog.workspaceDomain.length > 0
                            Layout.topMargin: 6
                            text: qsTr("Manage account & privacy in Slack ↗")
                            onClicked: slackClient.openExternalUrl("https://" + prefsDialog.workspaceDomain + ".slack.com/account/settings")
                        }

                        Item { Layout.fillHeight: true }
                    }

                    // 7: Advanced
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.margins: 22
                        spacing: 10

                        SectionHeading { text: qsTr("Input options") }

                        CheckBox {
                            text: qsTr("Press Enter to send messages (Shift+Enter for new line)")
                            checked: !prefsDialog.prefBool("enter_is_special_in_tbt", false)
                            onToggled: prefsDialog.setSlackPref("enter_is_special_in_tbt", !checked)
                        }

                        SectionDivider {}

                        SectionHeading { text: qsTr("Performance") }

                        CheckBox {
                            text: qsTr("Load only last workspace on startup")
                            enabled: !settings.unloadViewOnTeamSwitch
                            checked: settings.loadOnlyLastTeam || settings.unloadViewOnTeamSwitch
                            onToggled: settings.loadOnlyLastTeam = checked
                        }

                        CheckBox {
                            text: qsTr("Unload workspace views when switching (reduces memory)")
                            checked: settings.unloadViewOnTeamSwitch
                            onToggled: settings.unloadViewOnTeamSwitch = checked
                        }

                        SectionDivider {}

                        SectionHeading { text: qsTr("Search history") }

                        RowLayout {
                            spacing: 12
                            Label {
                                font.pixelSize: 13
                                color: Theme.secondary(prefsDialog.palette)
                                text: qsTr("%1 recent searches saved").arg(slackClient.searchHistory.length)
                            }
                            Button {
                                text: qsTr("Clear search history")
                                enabled: slackClient.searchHistory.length > 0
                                onClicked: slackClient.clearSearchHistory()
                            }
                        }

                        SectionDivider {}

                        SectionHeading { text: qsTr("Application settings") }

                        Button {
                            text: qsTr("Open application settings & OAuth…")
                            onClicked: {
                                prefsDialog.close()
                                settingsDialog.open()
                            }
                        }

                        Item { Layout.fillHeight: true }
                    }
                }
            }
        }
    }
}
