import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.iskrembilen 1.0
import ".."

Popup {
    id: menuPopup

    property string teamId: ""
    property string teamName: ""
    property User user: null

    property bool statusEditorOpen: false
    property string draftStatusText: ""
    property string draftStatusEmoji: ""

    signal profileRequested()
    signal preferencesRequested()
    signal notificationsRequested()
    signal signOutRequested()

    readonly property bool isAway: !!user && user.presence === User.Away
    readonly property bool isDnd: !!user && user.presence === User.Dnd
    readonly property bool hasStatus: !!user && ((user.status || "").length > 0 || (user.statusEmoji || "").length > 0)
    readonly property string workspaceDomain: teamId.length > 0 ? slackClient.teamDomain(teamId) : ""

    width: 288
    padding: 0
    modal: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    onAboutToShow: {
        statusEditorOpen = false
        draftStatusText = user ? (user.status || "") : ""
        draftStatusEmoji = user ? (user.statusEmoji || "") : ""
    }

    onClosed: {
        statusEditorOpen = false
    }

    Connections {
        target: emojiSelector
        enabled: menuPopup.opened
        function onEmojiSelected(emoji) {
            if (emojiSelector.state === "profilemenu" && emojiSelector.callerTeam === menuPopup.teamId && emoji !== "") {
                menuPopup.draftStatusEmoji = ":" + imagesCache.getNameByEmoji(emoji) + ":"
            }
        }
    }

    function presenceLabel() {
        if (!user) {
            return qsTr("Active")
        }
        switch (user.presence) {
        case User.Away: return qsTr("Away")
        case User.Dnd: return qsTr("Do not disturb")
        default: return qsTr("Active")
        }
    }

    function presenceColor() {
        if (!user) {
            return "#2bac76"
        }
        switch (user.presence) {
        case User.Dnd: return "#d95865"
        case User.Away: return "#f2994a"
        default: return "#2bac76"
        }
    }

    function saveQuickStatus() {
        if (!teamId.length) {
            return
        }
        slackClient.updateUserStatus(teamId, draftStatusText.trim(), draftStatusEmoji, 0)
        statusEditorOpen = false
        close()
    }

    background: Rectangle {
        radius: 10
        color: Theme.dark(menuPopup.palette) ? "#222529" : "#ffffff"
        border.width: 1
        border.color: Theme.cardBorder(menuPopup.palette)
    }

    component MenuRow: Rectangle {
        id: rowRoot
        property string labelText: ""
        property int labelTextFormat: Text.PlainText
        property string trailingText: ""
        property bool showChevron: false
        property bool showExternalIcon: false
        property bool destructive: false
        signal clicked()

        Layout.fillWidth: true
        Layout.preferredHeight: 34
        color: rowHover.hovered
               ? (Theme.dark(menuPopup.palette) ? "#1264a3" : Qt.alpha(menuPopup.palette.highlight, 0.14))
               : "transparent"

        readonly property bool darkHover: rowHover.hovered && Theme.dark(menuPopup.palette)

        HoverHandler { id: rowHover }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: rowRoot.clicked()
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            spacing: 8

            Label {
                Layout.fillWidth: true
                text: rowRoot.labelText
                textFormat: rowRoot.labelTextFormat
                elide: Text.ElideRight
                font.pixelSize: 14
                color: rowRoot.darkHover
                       ? "#ffffff"
                       : (rowRoot.destructive ? "#e01e5a" : Theme.primary(menuPopup.palette))
            }

            Label {
                visible: rowRoot.trailingText.length > 0
                text: rowRoot.trailingText
                font.pixelSize: 13
                color: rowRoot.darkHover ? Qt.alpha("#ffffff", 0.85) : Theme.muted(menuPopup.palette)
            }

            Label {
                visible: rowRoot.showChevron
                text: "›"
                font.pixelSize: 16
                color: rowRoot.darkHover ? "#ffffff" : Theme.muted(menuPopup.palette)
            }

            Canvas {
                visible: rowRoot.showExternalIcon
                Layout.preferredWidth: 14
                Layout.preferredHeight: 14
                readonly property color iconColor: rowRoot.darkHover ? "#ffffff" : Theme.muted(menuPopup.palette)
                onIconColorChanged: requestPaint()
                onPaint: {
                    const p = getContext("2d")
                    p.reset()
                    p.strokeStyle = iconColor
                    p.lineWidth = 1.4
                    p.lineCap = "round"
                    p.lineJoin = "round"
                    p.beginPath()
                    p.moveTo(8, 2); p.lineTo(12, 2); p.lineTo(12, 6)
                    p.moveTo(6, 8); p.lineTo(12, 2)
                    p.moveTo(11, 8); p.lineTo(11, 12); p.lineTo(2, 12); p.lineTo(2, 3); p.lineTo(6, 3)
                    p.stroke()
                }
            }
        }
    }

    contentItem: ColumnLayout {
        spacing: 0

        // Top user header + status box
        ColumnLayout {
            Layout.fillWidth: true
            Layout.topMargin: 14
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.bottomMargin: 10
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                RoundedAvatar {
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: 40
                    radius: 8
                    name: menuPopup.user ? (menuPopup.user.fullName || menuPopup.user.username || "") : ""
                    source: menuPopup.user && menuPopup.user.avatarUrl.toString()
                            ? "image://emoji/slack/" + menuPopup.user.avatarUrl : ""
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Label {
                        Layout.fillWidth: true
                        text: menuPopup.user ? (menuPopup.user.fullName || menuPopup.user.username || "") : ""
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        font.pixelSize: 15
                        font.bold: true
                        color: Theme.primary(menuPopup.palette)
                    }

                    RowLayout {
                        spacing: 6

                        Rectangle {
                            Layout.preferredWidth: 9
                            Layout.preferredHeight: 9
                            radius: 5
                            color: menuPopup.presenceColor()
                        }

                        Label {
                            text: menuPopup.presenceLabel()
                            font.pixelSize: 13
                            color: Theme.muted(menuPopup.palette)
                        }
                    }
                }
            }

            // Status button box
            Rectangle {
                id: statusBox
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                radius: 6
                color: statusBoxHover.hovered
                       ? Theme.cardSurfaceHover(menuPopup.palette)
                       : (Theme.dark(menuPopup.palette) ? "#1a1d21" : "#f8f9fa")
                border.width: 1
                border.color: menuPopup.statusEditorOpen
                              ? menuPopup.palette.highlight
                              : (statusBoxHover.hovered ? Theme.cardBorderHover(menuPopup.palette)
                                                        : Theme.cardBorder(menuPopup.palette))

                HoverHandler { id: statusBoxHover }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        menuPopup.statusEditorOpen = !menuPopup.statusEditorOpen
                        if (menuPopup.statusEditorOpen) {
                            quickStatusField.forceActiveFocus()
                        }
                    }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 8
                    spacing: 8

                    Canvas {
                        visible: !menuPopup.user || (menuPopup.user.statusEmoji || "").length === 0
                        Layout.preferredWidth: 18
                        Layout.preferredHeight: 18
                        readonly property color strokeColor: Theme.muted(menuPopup.palette)
                        onStrokeColorChanged: requestPaint()
                        onPaint: {
                            const p = getContext("2d")
                            p.reset()
                            p.strokeStyle = strokeColor
                            p.lineWidth = 1.4
                            p.beginPath()
                            p.arc(9, 9, 7.2, 0, Math.PI * 2)
                            p.stroke()
                            p.fillStyle = strokeColor
                            p.beginPath(); p.arc(6.6, 7.2, 1.0, 0, Math.PI * 2); p.fill()
                            p.beginPath(); p.arc(11.4, 7.2, 1.0, 0, Math.PI * 2); p.fill()
                            p.beginPath()
                            p.arc(9, 9.2, 3.6, 0.18 * Math.PI, 0.82 * Math.PI)
                            p.stroke()
                        }
                    }

                    UserStatusEmoji {
                        visible: !!menuPopup.user && (menuPopup.user.statusEmoji || "").length > 0
                        Layout.preferredWidth: 18
                        Layout.preferredHeight: 18
                        user: menuPopup.user
                    }

                    Label {
                        Layout.fillWidth: true
                        text: (menuPopup.user && (menuPopup.user.status || "").length > 0)
                              ? menuPopup.user.status
                              : qsTr("Update your status")
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        font.pixelSize: 13
                        color: (menuPopup.user && (menuPopup.user.status || "").length > 0)
                               ? Theme.primary(menuPopup.palette)
                               : Theme.muted(menuPopup.palette)
                    }

                    ToolButton {
                        visible: menuPopup.hasStatus
                        Layout.preferredWidth: 22
                        Layout.preferredHeight: 22
                        padding: 0
                        text: "×"
                        font.pixelSize: 15
                        focusPolicy: Qt.NoFocus
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Clear status")
                        onClicked: {
                            slackClient.updateUserStatus(menuPopup.teamId, "", "", 0)
                            menuPopup.draftStatusText = ""
                            menuPopup.draftStatusEmoji = ""
                            menuPopup.statusEditorOpen = false
                        }
                    }
                }
            }

            // Inline quick status editor
            ColumnLayout {
                Layout.fillWidth: true
                visible: menuPopup.statusEditorOpen
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    ToolButton {
                        id: quickEmojiBtn
                        Layout.preferredWidth: 34
                        Layout.preferredHeight: 34
                        padding: 0
                        focusPolicy: Qt.NoFocus
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Choose status emoji")
                        background: Rectangle {
                            radius: 6
                            color: quickEmojiBtn.hovered
                                   ? Theme.cardSurfaceHover(menuPopup.palette)
                                   : Theme.cardSurface(menuPopup.palette)
                            border.width: 1
                            border.color: Theme.cardBorder(menuPopup.palette)
                        }
                        contentItem: Item {
                            Image {
                                anchors.centerIn: parent
                                width: 18
                                height: 18
                                visible: menuPopup.draftStatusEmoji.length > 0
                                source: menuPopup.draftStatusEmoji.length > 0
                                        ? "image://emoji/" + menuPopup.draftStatusEmoji.replace(/:/g, "")
                                        : ""
                                fillMode: Image.PreserveAspectFit
                            }
                            Label {
                                anchors.centerIn: parent
                                visible: menuPopup.draftStatusEmoji.length === 0
                                text: "☺"
                                font.pixelSize: 16
                                color: Theme.muted(menuPopup.palette)
                            }
                        }
                        onClicked: {
                            const pt = quickEmojiBtn.mapToItem(emojiSelector.parent, 0, quickEmojiBtn.height + 4)
                            emojiSelector.x = Math.max(8, Math.min(window.width - emojiSelector.width - 8, pt.x))
                            emojiSelector.y = Math.max(8, Math.min(window.height - emojiSelector.height - 8, pt.y))
                            emojiSelector.state = "profilemenu"
                            emojiSelector.callerTeam = menuPopup.teamId
                            emojiSelector.open()
                        }
                    }

                    TextField {
                        id: quickStatusField
                        Layout.fillWidth: true
                        placeholderText: qsTr("What's your status?")
                        text: menuPopup.draftStatusText
                        font.pixelSize: 13
                        onTextChanged: menuPopup.draftStatusText = text
                        onAccepted: menuPopup.saveQuickStatus()
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Item { Layout.fillWidth: true }
                    Button {
                        text: qsTr("Cancel")
                        flat: true
                        implicitHeight: 30
                        onClicked: menuPopup.statusEditorOpen = false
                    }
                    Button {
                        text: qsTr("Save")
                        highlighted: true
                        implicitHeight: 30
                        onClicked: menuPopup.saveQuickStatus()
                    }
                }
            }
        }

        // Presence & Notifications
        MenuRow {
            labelText: menuPopup.isAway
                       ? qsTr("Set yourself as <b>active</b>")
                       : qsTr("Set yourself as <b>away</b>")
            labelTextFormat: Text.RichText
            onClicked: {
                if (menuPopup.isDnd) {
                    slackClient.cancelDnD(menuPopup.teamId)
                }
                slackClient.setPresence(menuPopup.teamId, !menuPopup.isAway)
                menuPopup.close()
            }
        }

        MenuRow {
            id: notificationsRow
            labelText: qsTr("Notifications")
            trailingText: menuPopup.isDnd ? qsTr("Paused") : qsTr("On")
            showChevron: true
            onClicked: notificationsSubmenu.open()

            Menu {
                id: notificationsSubmenu
                x: notificationsRow.width - 4
                y: 0

                MenuItem {
                    visible: menuPopup.isDnd
                    height: visible ? implicitHeight : 0
                    text: qsTr("Resume notifications")
                    onTriggered: {
                        slackClient.cancelDnD(menuPopup.teamId)
                        menuPopup.close()
                    }
                }
                MenuItem {
                    text: qsTr("Pause for 30 minutes")
                    onTriggered: {
                        slackClient.setDnD(menuPopup.teamId, 30)
                        menuPopup.close()
                    }
                }
                MenuItem {
                    text: qsTr("Pause for 1 hour")
                    onTriggered: {
                        slackClient.setDnD(menuPopup.teamId, 60)
                        menuPopup.close()
                    }
                }
                MenuItem {
                    text: qsTr("Pause for 2 hours")
                    onTriggered: {
                        slackClient.setDnD(menuPopup.teamId, 120)
                        menuPopup.close()
                    }
                }
                MenuSeparator {}
                MenuItem {
                    text: qsTr("Custom…")
                    onTriggered: {
                        menuPopup.close()
                        menuPopup.notificationsRequested()
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            Layout.topMargin: 6
            Layout.bottomMargin: 6
            color: Theme.divider(menuPopup.palette)
        }

        // Profile, Preferences, Account settings
        MenuRow {
            labelText: qsTr("Profile")
            onClicked: {
                menuPopup.close()
                menuPopup.profileRequested()
            }
        }

        MenuRow {
            labelText: qsTr("Preferences")
            onClicked: {
                menuPopup.close()
                menuPopup.preferencesRequested()
            }
        }

        MenuRow {
            visible: menuPopup.workspaceDomain.length > 0
            labelText: qsTr("Account settings")
            showExternalIcon: true
            onClicked: {
                slackClient.openExternalUrl("https://" + menuPopup.workspaceDomain + ".slack.com/account/settings")
                menuPopup.close()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            Layout.topMargin: 6
            Layout.bottomMargin: 6
            color: Theme.divider(menuPopup.palette)
        }

        // Sign out
        MenuRow {
            Layout.bottomMargin: 6
            labelText: menuPopup.teamName.length > 0
                       ? qsTr("Sign out of %1").arg(menuPopup.teamName)
                       : qsTr("Sign out")
            onClicked: {
                menuPopup.close()
                menuPopup.signOutRequested()
            }
        }
    }
}
