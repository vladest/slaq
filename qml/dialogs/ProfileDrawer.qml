import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as QQDialogs

import com.iskrembilen 1.0
import ".."
import "../components"

PanelDrawer {
    id: profileDrawer

    y: Theme.paddingMedium
    bottomMargin: Theme.paddingMedium

    edge: Qt.RightEdge
    width: Math.min(480, Math.max(340, 0.36 * window.width))
    height: window.height - Theme.paddingMedium

    property string teamId: ""
    property User user: null

    property string selectedFile: ""
    property string draftRealName: ""
    property string draftDisplayName: ""
    property string draftTitle: ""
    property string draftPronouns: ""
    property string draftPhone: ""
    property string draftStatusText: ""
    property string draftStatusEmoji: ""

    property int cropX: 0
    property int cropY: 0
    property int cropW: 0
    property int xLeft: 0
    property int xRight: 0
    property int yDown: 0
    property int yUp: 0

    readonly property var userDetails: user ? (user.profileDetails || ({})) : ({})
    readonly property bool profileModified: {
        if (!user) {
            return false
        }
        const origRealName = user.fullName || ""
        const origDisplayName = userDetails.display_name || ""
        const origTitle = userDetails.title || ""
        const origPronouns = userDetails.pronouns || ""
        const origPhone = userDetails.phone || ""
        const origStatusText = user.status || ""
        const origStatusEmoji = user.statusEmoji || ""
        return draftRealName !== origRealName
               || draftDisplayName !== origDisplayName
               || draftTitle !== origTitle
               || draftPronouns !== origPronouns
               || draftPhone !== origPhone
               || draftStatusText !== origStatusText
               || draftStatusEmoji !== origStatusEmoji
    }
    readonly property bool hasChanges: profileModified || selectedFile.length > 0

    function loadDrafts() {
        selectedFile = ""
        if (!user) {
            draftRealName = ""
            draftDisplayName = ""
            draftTitle = ""
            draftPronouns = ""
            draftPhone = ""
            draftStatusText = ""
            draftStatusEmoji = ""
            return
        }
        const d = user.profileDetails || ({})
        draftRealName = user.fullName || ""
        draftDisplayName = d.display_name || ""
        draftTitle = d.title || ""
        draftPronouns = d.pronouns || ""
        draftPhone = d.phone || ""
        draftStatusText = user.status || ""
        draftStatusEmoji = user.statusEmoji || ""
    }

    function openFor(workspaceId, profileUser) {
        teamId = workspaceId || ""
        user = profileUser || null
        loadDrafts()
        open()
    }

    function calculateAvatarCrop() {
        cropX = Math.max(0, Math.round(xLeft - cropPreview.startX))
        cropW = Math.max(0, Math.round(xRight - xLeft))
        cropY = Math.max(0, Math.round(yUp - cropPreview.startY))
    }

    function saveChanges() {
        if (!user || !teamId.length) {
            return
        }
        if (profileModified) {
            const d = user.profileDetails || ({})
            const changed = {}
            if (draftRealName !== (user.fullName || "")) {
                changed["real_name"] = draftRealName.trim()
            }
            if (draftDisplayName !== (d.display_name || "")) {
                changed["display_name"] = draftDisplayName.trim()
            }
            if (draftTitle !== (d.title || "")) {
                changed["title"] = draftTitle.trim()
            }
            if (draftPronouns !== (d.pronouns || "")) {
                changed["pronouns"] = draftPronouns.trim()
            }
            if (draftPhone !== (d.phone || "")) {
                changed["phone"] = draftPhone.trim()
            }
            if (draftStatusText !== (user.status || "") || draftStatusEmoji !== (user.statusEmoji || "")) {
                changed["status_text"] = draftStatusText.trim()
                changed["status_emoji"] = draftStatusEmoji
            }
            if (Object.keys(changed).length > 0) {
                slackClient.updateUserProfile(teamId, changed)
            }
        }
        if (selectedFile.length > 0) {
            calculateAvatarCrop()
            slackClient.updateUserAvatar(teamId, selectedFile, cropW, cropX, cropY)
        }
        close()
    }

    onAboutToShow: loadDrafts()
    onClosed: selectedFile = ""

    Connections {
        target: emojiSelector
        enabled: profileDrawer.opened
        function onEmojiSelected(emoji) {
            if (emojiSelector.state === "profiledrawer" && emojiSelector.callerTeam === profileDrawer.teamId && emoji !== "") {
                profileDrawer.draftStatusEmoji = ":" + imagesCache.getNameByEmoji(emoji) + ":"
            }
        }
    }

    Connections {
        target: navigationState
        function onTeamChanged() {
            if (profileDrawer.opened) {
                profileDrawer.close()
            }
        }
    }

    QQDialogs.FileDialog {
        id: fileDialog
        title: qsTr("Choose profile photo")
        nameFilters: [ qsTr("Image files (*.jpg *.jpeg *.png *.gif)") ]
        onAccepted: {
            profileDrawer.selectedFile = fileDialog.selectedFile
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.paddingMedium
        spacing: Theme.paddingSmall

        // Drawer header
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Label {
                Layout.fillWidth: true
                text: qsTr("Edit profile")
                font.bold: true
                font.pixelSize: Theme.fontSizeLarge
                color: Theme.primary(profileDrawer.palette)
            }

            ToolButton {
                text: "✕"
                font.pixelSize: 16
                focusPolicy: Qt.NoFocus
                Accessible.name: qsTr("Close")
                onClicked: profileDrawer.close()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.divider(profileDrawer.palette)
        }

        ScrollView {
            id: editorScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth
            ScrollBar.vertical: ModernScrollBar {}

            ColumnLayout {
                width: editorScroll.availableWidth
                spacing: 14
                enabled: profileDrawer.user !== null

                // Photo section
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 6
                    spacing: 10

                    // Standard avatar preview (when no new file selected)
                    Item {
                        visible: profileDrawer.selectedFile.length === 0
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: 168
                        Layout.preferredHeight: 168

                        RoundedAvatar {
                            anchors.fill: parent
                            radius: 14
                            name: profileDrawer.user
                                  ? (profileDrawer.user.fullName || profileDrawer.user.username || "")
                                  : ""
                            source: profileDrawer.user && profileDrawer.user.avatarUrl.toString()
                                    ? "image://emoji/slack/" + profileDrawer.user.avatarUrl : ""
                        }

                        Rectangle {
                            anchors.fill: parent
                            radius: 14
                            color: Qt.alpha("#000000", 0.48)
                            visible: avatarHover.hovered
                            Label {
                                anchors.centerIn: parent
                                text: qsTr("Change photo")
                                color: "#ffffff"
                                font.bold: true
                                font.pixelSize: 13
                            }
                        }

                        HoverHandler { id: avatarHover }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: fileDialog.open()
                        }
                    }

                    // Interactive square cropper (only when uploading a new image)
                    RowLayout {
                        visible: profileDrawer.selectedFile.length > 0
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 8

                        Image {
                            id: cropPreview
                            property real startX: 0
                            property real startY: 0
                            Layout.preferredWidth: 200
                            Layout.preferredHeight: 200
                            source: profileDrawer.selectedFile
                            fillMode: Image.PreserveAspectFit
                            onStatusChanged: {
                                if (cropPreview.status === Image.Ready) {
                                    startX = (width - paintedWidth) / 2
                                    startY = (height - paintedHeight) / 2
                                    const side = Math.min(paintedWidth, paintedHeight)
                                    profileDrawer.xLeft = Math.round(startX + (paintedWidth - side) / 2)
                                    profileDrawer.xRight = Math.round(profileDrawer.xLeft + side)
                                    profileDrawer.yUp = Math.round(startY + (paintedHeight - side) / 2)
                                    profileDrawer.yDown = Math.round(profileDrawer.yUp + side)
                                    cropSlider.setValues(1.0 - profileDrawer.yDown / height,
                                                         1.0 - profileDrawer.yUp / height)
                                }
                            }

                            Rectangle {
                                id: cropBox
                                x: profileDrawer.xLeft
                                y: profileDrawer.yUp
                                width: Math.max(24, profileDrawer.xRight - profileDrawer.xLeft)
                                height: Math.max(24, profileDrawer.yDown - profileDrawer.yUp)
                                color: Qt.alpha(profileDrawer.palette.highlight, 0.24)
                                border.width: 2
                                border.color: profileDrawer.palette.highlight

                                onXChanged: {
                                    if (cropDrag.drag.active) {
                                        const w = width
                                        profileDrawer.xLeft = Math.round(x)
                                        profileDrawer.xRight = Math.round(x + w)
                                    }
                                }
                                onYChanged: {
                                    if (cropDrag.drag.active) {
                                        const h = height
                                        profileDrawer.yUp = Math.round(y)
                                        profileDrawer.yDown = Math.round(y + h)
                                        cropSlider.setValues(1.0 - profileDrawer.yDown / cropPreview.height,
                                                             1.0 - profileDrawer.yUp / cropPreview.height)
                                    }
                                }

                                MouseArea {
                                    id: cropDrag
                                    anchors.fill: parent
                                    cursorShape: Qt.SizeAllCursor
                                    preventStealing: true
                                    drag.target: cropBox
                                    drag.axis: Drag.XAndYAxis
                                    drag.minimumX: cropPreview.startX
                                    drag.minimumY: cropPreview.startY
                                    drag.maximumX: cropPreview.startX + cropPreview.paintedWidth - cropBox.width
                                    drag.maximumY: cropPreview.startY + cropPreview.paintedHeight - cropBox.height
                                }
                            }
                        }

                        RangeSlider {
                            id: cropSlider
                            orientation: Qt.Vertical
                            Layout.preferredHeight: 200
                            first.onPositionChanged: {
                                if (first.pressed) {
                                    const newDown = cropPreview.height * (1.0 - first.value)
                                    const side = Math.max(24, Math.min(newDown - profileDrawer.yUp,
                                                                       cropPreview.paintedWidth))
                                    profileDrawer.yDown = Math.round(profileDrawer.yUp + side)
                                    profileDrawer.xRight = Math.round(Math.min(cropPreview.startX + cropPreview.paintedWidth,
                                                                               profileDrawer.xLeft + side))
                                }
                            }
                            second.onPositionChanged: {
                                if (second.pressed) {
                                    const newUp = cropPreview.height * (1.0 - second.value)
                                    const side = Math.max(24, Math.min(profileDrawer.yDown - newUp,
                                                                       cropPreview.paintedWidth))
                                    profileDrawer.yUp = Math.round(profileDrawer.yDown - side)
                                    profileDrawer.xLeft = Math.round(Math.max(cropPreview.startX,
                                                                              profileDrawer.xRight - side))
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 8

                        Button {
                            text: profileDrawer.selectedFile.length > 0
                                  ? qsTr("Choose another photo")
                                  : qsTr("Upload photo")
                            onClicked: fileDialog.open()
                        }

                        Button {
                            visible: profileDrawer.selectedFile.length > 0
                            text: qsTr("Cancel photo")
                            flat: true
                            onClicked: profileDrawer.selectedFile = ""
                        }
                    }

                    // Read-only identity metadata
                    Label {
                        Layout.alignment: Qt.AlignHCenter
                        visible: text.length > 0
                        font.pixelSize: 12
                        color: Theme.muted(profileDrawer.palette)
                        text: {
                            if (!profileDrawer.user) return ""
                            const parts = []
                            if (profileDrawer.user.username) parts.push("@" + profileDrawer.user.username)
                            if (profileDrawer.userDetails.timezone) parts.push(profileDrawer.userDetails.timezone)
                            return parts.join("  ·  ")
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: Theme.divider(profileDrawer.palette)
                }

                // Status editor
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Label {
                        text: qsTr("Status")
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        color: Theme.muted(profileDrawer.palette)
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        ToolButton {
                            id: statusEmojiButton
                            Layout.preferredWidth: 38
                            Layout.preferredHeight: 38
                            padding: 0
                            focusPolicy: Qt.NoFocus
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Choose status emoji")
                            background: Rectangle {
                                radius: 6
                                color: statusEmojiButton.hovered
                                       ? Theme.cardSurfaceHover(profileDrawer.palette)
                                       : Theme.cardSurface(profileDrawer.palette)
                                border.width: 1
                                border.color: Theme.cardBorder(profileDrawer.palette)
                            }
                            contentItem: Item {
                                Image {
                                    anchors.centerIn: parent
                                    width: 22
                                    height: 22
                                    visible: profileDrawer.draftStatusEmoji.length > 0
                                    source: profileDrawer.draftStatusEmoji.length > 0
                                            ? "image://emoji/" + profileDrawer.draftStatusEmoji.replace(/:/g, "")
                                            : ""
                                    fillMode: Image.PreserveAspectFit
                                }
                                Label {
                                    anchors.centerIn: parent
                                    visible: profileDrawer.draftStatusEmoji.length === 0
                                    text: "☺"
                                    font.pixelSize: 18
                                    color: Theme.muted(profileDrawer.palette)
                                }
                            }
                            onClicked: {
                                const pt = statusEmojiButton.mapToItem(emojiSelector.parent, 0, statusEmojiButton.height + 4)
                                emojiSelector.x = Math.max(8, Math.min(window.width - emojiSelector.width - 8, pt.x))
                                emojiSelector.y = Math.max(8, Math.min(window.height - emojiSelector.height - 8, pt.y))
                                emojiSelector.state = "profiledrawer"
                                emojiSelector.callerTeam = profileDrawer.teamId
                                emojiSelector.open()
                            }
                        }

                        TextField {
                            Layout.fillWidth: true
                            placeholderText: qsTr("What's your status?")
                            text: profileDrawer.draftStatusText
                            font.pixelSize: 14
                            onTextChanged: profileDrawer.draftStatusText = text
                        }

                        ToolButton {
                            visible: profileDrawer.draftStatusText.length > 0 || profileDrawer.draftStatusEmoji.length > 0
                            Layout.preferredWidth: 32
                            Layout.preferredHeight: 32
                            padding: 0
                            text: "×"
                            font.pixelSize: 18
                            focusPolicy: Qt.NoFocus
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Clear status")
                            onClicked: {
                                profileDrawer.draftStatusText = ""
                                profileDrawer.draftStatusEmoji = ""
                            }
                        }
                    }
                }

                // Profile fields
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Label {
                        text: qsTr("Full name")
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        color: Theme.muted(profileDrawer.palette)
                    }
                    TextField {
                        Layout.fillWidth: true
                        placeholderText: qsTr("Full name")
                        text: profileDrawer.draftRealName
                        font.pixelSize: 14
                        onTextChanged: profileDrawer.draftRealName = text
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Label {
                        text: qsTr("Display name")
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        color: Theme.muted(profileDrawer.palette)
                    }
                    TextField {
                        Layout.fillWidth: true
                        placeholderText: qsTr("Display name")
                        text: profileDrawer.draftDisplayName
                        font.pixelSize: 14
                        onTextChanged: profileDrawer.draftDisplayName = text
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Label {
                        text: qsTr("Title")
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        color: Theme.muted(profileDrawer.palette)
                    }
                    TextField {
                        Layout.fillWidth: true
                        placeholderText: qsTr("What I do")
                        text: profileDrawer.draftTitle
                        font.pixelSize: 14
                        onTextChanged: profileDrawer.draftTitle = text
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Label {
                        text: qsTr("Pronouns")
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        color: Theme.muted(profileDrawer.palette)
                    }
                    TextField {
                        Layout.fillWidth: true
                        placeholderText: qsTr("e.g. they/them")
                        text: profileDrawer.draftPronouns
                        font.pixelSize: 14
                        onTextChanged: profileDrawer.draftPronouns = text
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Label {
                        text: qsTr("Phone")
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        color: Theme.muted(profileDrawer.palette)
                    }
                    TextField {
                        Layout.fillWidth: true
                        placeholderText: qsTr("Phone number")
                        text: profileDrawer.draftPhone
                        font.pixelSize: 14
                        onTextChanged: profileDrawer.draftPhone = text
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.bottomMargin: 8
                    visible: !!profileDrawer.user && (profileDrawer.user.email || "").length > 0
                    spacing: 4
                    Label {
                        text: qsTr("Email address")
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        color: Theme.muted(profileDrawer.palette)
                    }
                    TextField {
                        Layout.fillWidth: true
                        text: profileDrawer.user ? (profileDrawer.user.email || "") : ""
                        readOnly: true
                        opacity: 0.72
                        font.pixelSize: 14
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.divider(profileDrawer.palette)
        }

        // Sticky footer buttons
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Item { Layout.fillWidth: true }

            Button {
                text: qsTr("Cancel")
                flat: true
                onClicked: profileDrawer.close()
            }

            Button {
                text: qsTr("Save changes")
                highlighted: true
                enabled: profileDrawer.hasChanges
                onClicked: profileDrawer.saveChanges()
            }
        }
    }
}
