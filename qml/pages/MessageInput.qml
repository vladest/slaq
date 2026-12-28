import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs as QQDialogs
import QtQuick.Window
import QtQuick.Layouts
import QtCore
import SlackComponents 1.0
import ".."
import "../dialogs"
import "../components"

ColumnLayout {
    id: messageInputColumn

    property string placeholder: ""
    property alias messageInput: messageInput
    property int cursorX: mapFromItem(messageInput, messageInput.cursorRectangle.x, messageInput.cursorRectangle.y).x

    readonly property bool nickPopupVisible: nickPopup.visible
    property var nickSuggestions: []
    property int currentNickSuggestionIndex: 0
    property bool updating: false
    property var messagesModel
    property string messageSlackTime
    property string threadTs: ""

    property bool showFormattingBar: true
    property bool enterToSend: true
    readonly property bool hasContent: !composer.isEmpty || pendingAttachments.count > 0

    signal sendMessage(string content, string blocksJson, string accentColor)
    function showNickPopup() { if (enabled) nickPopup.open() }
    function hideNickPopup() { if (nickPopup) nickPopup.close() }
    onEnabledChanged: if (!enabled) hideNickPopup()
    function editLatestMessage() {
        if (!messagesModel)
            return
        const message = messagesModel.latestEditableMessage(teamRoot.teamClient.teamInfo().selfId)
        if (message.ts)
            beginEdit(message.ts, message.text)
    }

    function beginEdit(ts, text) {
        messageSlackTime = ts
        updating = true
        loadForEdit(text)
    }

    Layout.fillWidth: true
    Layout.leftMargin: 16
    Layout.rightMargin: 16
    Layout.bottomMargin: 16
    spacing: 4

    onFocusChanged: if (focus) { messageInput.forceActiveFocus() }

    RichTextComposer {
        id: composer
        document: messageInput.textDocument
        cursorPosition: messageInput.cursorPosition
        selectionStart: messageInput.selectionStart
        selectionEnd: messageInput.selectionEnd
        onCursorPositionRequested: function(pos) {
            messageInput.cursorPosition = Math.max(0, Math.min(pos, messageInput.length))
        }
    }

    ListModel {
        id: pendingAttachments
    }

    function addAttachmentPath(pathOrUrl) {
        if (!pathOrUrl || pathOrUrl.toString().length === 0) {
            return
        }
        const localPath = composer.toLocalFilePath(pathOrUrl.toString())
        if (localPath.length === 0) {
            return
        }
        for (var i = 0; i < pendingAttachments.count; ++i) {
            if (pendingAttachments.get(i).filePath === localPath) {
                return
            }
        }
        pendingAttachments.append({
            "filePath": localPath,
            "fileUrl": composer.toFileUrl(localPath),
            "fileName": composer.fileNameForPath(localPath),
            "category": composer.mediaCategory(localPath)
        })
    }

    function loadForEdit(markdownText) {
        composer.loadSlackMarkdown(markdownText)
        messageInput.forceActiveFocus()
    }

    function insertMention(username) {
        if (!username || username.length === 0) {
            return
        }
        composer.insertTextAtCursor("@" + username + " ")
        messageInput.forceActiveFocus()
    }

    function insertSuggestion() {
        if (nickSuggestions.length === 0) {
            return
        }
        const idx = Math.max(0, Math.min(currentNickSuggestionIndex, nickSuggestions.length - 1))
        composer.replaceNickAtCursor(nickSuggestions[idx])
    }

    function openLinkPopup() {
        linkPopup.initialText = composer.currentLinkText
        linkPopup.initialUrl = composer.currentLinkUrl
        linkPopup.x = Math.max(8, Math.min(composerCard.width - linkPopup.width - 8, 120))
        linkPopup.y = -linkPopup.implicitHeight - 6
        linkPopup.open()
    }

    function handleSendMessage() {
        const md = composer.toSlackMarkdown()
        const blocks = composer.toSlackBlocksJson()
        const accent = composer.accentColor.a > 0 ? composer.accentColor.toString() : ""
        const attachCount = pendingAttachments.count

        if (md.trim().length === 0 && attachCount === 0) {
            return
        }

        if (attachCount > 0 && channelRoot && channelRoot.channel) {
            for (var i = 0; i < attachCount; ++i) {
                const item = pendingAttachments.get(i)
                const comment = (i === 0) ? md : ""
                slackClient.postFile(teamRoot.workspaceId, channelRoot.channel.id,
                                     item.filePath, item.fileName, comment, threadTs)
            }
            pendingAttachments.clear()
            composer.clearDocument()
            Qt.inputMethod.hide()
            return
        }

        composer.clearDocument()
        Qt.inputMethod.hide()
        sendMessage(md, blocks, accent)
    }

    Timer {
        id: userTypingTimer
        interval: 3000

    }

    Popup {
        id: nickPopup
        visible: false
        modal: false
        width: 200
        height: Math.min(180, nickSuggestionsView.contentHeight + 2 * padding)
        x: Math.max(0, Math.min(messageInputColumn.width - width, messageInputColumn.cursorX))
        y: -height
        focus: false
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside | Popup.CloseMultiple

        background: Rectangle {
            width: parent.width
            height: parent.height - nickPopup.padding
            radius: 10
            color: palette.base

            border.color: "lightGray"
        }

        ListView {
            id: nickSuggestionsView
            anchors.fill: parent
            anchors.margins: 5
            model: messageInputColumn.nickSuggestions
            clip: true
            ScrollBar.vertical: ModernScrollBar {}

            delegate: Label {
                text: modelData
                font.bold: index === messageInputColumn.currentNickSuggestionIndex
                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        messageInputColumn.currentNickSuggestionIndex = index
                        messageInputColumn.insertSuggestion()
                        nickPopup.close()
                    }
                }
            }
        }
    }

    // Popups anchored to composer
    TextStylePopup {
        id: textStylePopup
        composer: composer
        onRestoreFocus: messageInput.forceActiveFocus()
    }

    LinkInsertPopup {
        id: linkPopup
        onLinkAccepted: function(url, label) {
            composer.insertLink(url, label)
        }
        onRestoreFocus: messageInput.forceActiveFocus()
    }

    QQDialogs.FileDialog {
        id: imageFileDialog
        title: qsTr("Attach image")
        fileMode: QQDialogs.FileDialog.OpenFiles
        currentFolder: StandardPaths.writableLocation(StandardPaths.PicturesLocation)
        nameFilters: [
            qsTr("Images (*.png *.jpg *.jpeg *.gif *.webp *.bmp *.svg)"),
            qsTr("All files (*)")
        ]
        onAccepted: {
            for (var i = 0; i < selectedFiles.length; ++i) {
                addAttachmentPath(selectedFiles[i])
            }
            messageInput.forceActiveFocus()
        }
    }

    QQDialogs.FileDialog {
        id: videoFileDialog
        title: qsTr("Attach video")
        fileMode: QQDialogs.FileDialog.OpenFiles
        currentFolder: StandardPaths.writableLocation(StandardPaths.MoviesLocation)
        nameFilters: [
            qsTr("Videos (*.mp4 *.mov *.webm *.mkv *.avi *.m4v)"),
            qsTr("All files (*)")
        ]
        onAccepted: {
            for (var i = 0; i < selectedFiles.length; ++i) {
                addAttachmentPath(selectedFiles[i])
            }
            messageInput.forceActiveFocus()
        }
    }

    QQDialogs.FileDialog {
        id: anyFileDialog
        title: qsTr("Attach file")
        fileMode: QQDialogs.FileDialog.OpenFiles
        currentFolder: StandardPaths.writableLocation(StandardPaths.HomeLocation)
        nameFilters: [ qsTr("All files (*)") ]
        onAccepted: {
            for (var i = 0; i < selectedFiles.length; ++i) {
                addAttachmentPath(selectedFiles[i])
            }
            messageInput.forceActiveFocus()
        }
    }

    ToolButton {
        Layout.maximumWidth: messageInputColumn.width
        visible: !!composer.writingIssue.before
        text: visible ? (composer.writingIssue.spelling ? qsTr("Spelling: %1 → %2") : qsTr("Grammar: %1 → %2")).arg(composer.writingIssue.before)
                                                .arg(composer.writingIssue.after) : ""
        onClicked: {
            composer.applyGrammarIssue(composer.writingIssue)
            messageInput.forceActiveFocus()
        }
    }

    // Main Slack-style rounded composer card
    Rectangle {
        id: composerCard
        Layout.fillWidth: true
        implicitHeight: composerContent.implicitHeight + 2
        radius: 10
        color: Qt.rgba(window.palette.windowText.r, window.palette.windowText.g, window.palette.windowText.b, 0.04)
        border.width: dropArea.containsDrag ? 2 : 1
        border.color: dropArea.containsDrag
                      ? "#1d9bd1"
                      : (messageInput.activeFocus
                         ? Qt.rgba(window.palette.windowText.r, window.palette.windowText.g, window.palette.windowText.b, 0.40)
                         : Qt.rgba(window.palette.windowText.r, window.palette.windowText.g, window.palette.windowText.b, 0.20))

        // Left accent stripe preview when message accent color is chosen
        Rectangle {
            visible: composer.accentColor.a > 0
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.margins: 2
            width: 4
            radius: 2
            color: composer.accentColor
            z: 2
        }

        ColumnLayout {
            id: composerContent
            anchors.fill: parent
            anchors.margins: 1
            spacing: 0

            // Edit mode banner
            Rectangle {
                visible: messageInputColumn.updating
                Layout.fillWidth: true
                Layout.preferredHeight: 28
                radius: 7
                color: Qt.rgba(0.925, 0.698, 0.180, 0.16)

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 8
                    spacing: 8

                    Label {
                        text: qsTr("Editing message")
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        color: "#ecb22e"
                    }

                    Item { Layout.fillWidth: true }

                    AbstractButton {
                        id: cancelEditBtn
                        implicitHeight: 22
                        implicitWidth: cancelEditLbl.implicitWidth + 12
                        hoverEnabled: true
                        onClicked: {
                            messageInputColumn.updating = false
                            composer.clearDocument()
                            messageInput.forceActiveFocus()
                        }
                        background: Rectangle {
                            radius: 4
                            color: cancelEditBtn.hovered
                                   ? Qt.rgba(window.palette.windowText.r, window.palette.windowText.g, window.palette.windowText.b, 0.12)
                                   : "transparent"
                        }
                        contentItem: Label {
                            id: cancelEditLbl
                            text: qsTr("Cancel")
                            font.pixelSize: 11
                            opacity: 0.85
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
            }

            // Top Formatting Toolbar (Slack style)
            Item {
                id: topToolbar
                visible: messageInputColumn.showFormattingBar
                Layout.fillWidth: true
                Layout.preferredHeight: visible ? 34 : 0

                Rectangle {
                    anchors.fill: parent
                    radius: 7
                    color: Qt.rgba(window.palette.windowText.r, window.palette.windowText.g, window.palette.windowText.b, 0.03)
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    spacing: 2

                    ComposerToolbarButton {
                        text: "B"
                        boldLabel: true
                        active: composer.bold
                        tooltipText: qsTr("Bold (Ctrl+B)")
                        onClicked: {
                            composer.toggleBold()
                            messageInput.forceActiveFocus()
                        }
                    }

                    ComposerToolbarButton {
                        text: "I"
                        italicLabel: true
                        active: composer.italic
                        tooltipText: qsTr("Italic (Ctrl+I)")
                        onClicked: {
                            composer.toggleItalic()
                            messageInput.forceActiveFocus()
                        }
                    }

                    ComposerToolbarButton {
                        text: "U"
                        underlineLabel: true
                        active: composer.underline
                        tooltipText: qsTr("Underline (Ctrl+U)")
                        onClicked: {
                            composer.toggleUnderline()
                            messageInput.forceActiveFocus()
                        }
                    }

                    ComposerToolbarButton {
                        text: "S"
                        strikeoutLabel: true
                        active: composer.strikeout
                        tooltipText: qsTr("Strikethrough (Ctrl+Shift+X)")
                        onClicked: {
                            composer.toggleStrikeout()
                            messageInput.forceActiveFocus()
                        }
                    }

                    // Paragraph / Font / Color dropdown (¶ ▾)
                    ComposerToolbarButton {
                        id: styleMenuBtn
                        implicitWidth: 38
                        active: composer.headingLevel > 0 || composer.fontFamily.length > 0
                                || composer.textColor.a > 0 || composer.highlightColor.a > 0
                                || composer.accentColor.a > 0
                        tooltipText: qsTr("Paragraph, font & colors")
                        onClicked: {
                            textStylePopup.x = Math.max(4, Math.min(composerCard.width - textStylePopup.width - 4, styleMenuBtn.x))
                            textStylePopup.y = -textStylePopup.implicitHeight - 6
                            textStylePopup.open()
                        }
                        contentItem: Item {
                            Row {
                                anchors.centerIn: parent
                                spacing: 2
                                Label {
                                    text: "¶"
                                    font.pixelSize: 14
                                    color: composer.textColor.a > 0
                                           ? composer.textColor
                                           : (styleMenuBtn.active ? "#1d9bd1" : styleMenuBtn.palette.windowText)
                                    opacity: styleMenuBtn.active || styleMenuBtn.hovered ? 1.0 : 0.78
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                                Label {
                                    text: "▾"
                                    font.pixelSize: 10
                                    color: styleMenuBtn.active ? "#1d9bd1" : styleMenuBtn.palette.windowText
                                    opacity: 0.7
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                            }
                        }
                    }

                    // Divider
                    Rectangle {
                        Layout.preferredWidth: 1
                        Layout.preferredHeight: 16
                        Layout.leftMargin: 4
                        Layout.rightMargin: 4
                        color: window.palette.windowText
                        opacity: 0.18
                    }

                    // Link button
                    ComposerToolbarButton {
                        id: linkBtn
                        active: composer.hasLink
                        tooltipText: qsTr("Link (Ctrl+K)")
                        onClicked: openLinkPopup()
                        contentItem: Canvas {
                            anchors.fill: parent
                            property color strokeColor: linkBtn.active ? "#1d9bd1" : linkBtn.palette.windowText
                            property real strokeAlpha: linkBtn.active || linkBtn.hovered ? 1.0 : 0.78
                            onStrokeColorChanged: requestPaint()
                            onStrokeAlphaChanged: requestPaint()
                            onPaint: {
                                var ctx = getContext("2d")
                                ctx.clearRect(0, 0, width, height)
                                ctx.save()
                                ctx.globalAlpha = strokeAlpha
                                ctx.strokeStyle = strokeColor
                                ctx.lineWidth = 1.6
                                ctx.lineCap = "round"
                                ctx.translate(width / 2, height / 2)
                                ctx.rotate(-Math.PI / 4)
                                // Left ring
                                ctx.beginPath()
                                ctx.roundedRect(-7.5, -2.6, 6.8, 5.2, 2.5, 2.5)
                                ctx.stroke()
                                // Right ring
                                ctx.beginPath()
                                ctx.roundedRect(0.7, -2.6, 6.8, 5.2, 2.5, 2.5)
                                ctx.stroke()
                                // Center connector
                                ctx.beginPath()
                                ctx.moveTo(-2.5, 0)
                                ctx.lineTo(2.5, 0)
                                ctx.stroke()
                                ctx.restore()
                            }
                        }
                    }

                    // Ordered list (1. 2. 3.)
                    ComposerToolbarButton {
                        id: orderedListBtn
                        active: composer.orderedList
                        tooltipText: qsTr("Ordered list (Ctrl+Shift+7)")
                        onClicked: {
                            composer.toggleOrderedList()
                            messageInput.forceActiveFocus()
                        }
                        contentItem: Item {
                            Column {
                                anchors.centerIn: parent
                                spacing: 2
                                Repeater {
                                    model: ["1", "2"]
                                    Row {
                                        spacing: 3
                                        Label {
                                            text: modelData
                                            font.pixelSize: 8
                                            font.bold: true
                                            color: orderedListBtn.active ? "#1d9bd1" : window.palette.windowText
                                            opacity: orderedListBtn.active || orderedListBtn.hovered ? 1.0 : 0.78
                                        }
                                        Rectangle {
                                            width: 9
                                            height: 1.5
                                            radius: 1
                                            anchors.verticalCenter: parent.verticalCenter
                                            color: orderedListBtn.active ? "#1d9bd1" : window.palette.windowText
                                            opacity: orderedListBtn.active || orderedListBtn.hovered ? 1.0 : 0.78
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Bulleted list (•)
                    ComposerToolbarButton {
                        id: bulletListBtn
                        active: composer.bulletList
                        tooltipText: qsTr("Bulleted list (Ctrl+Shift+8)")
                        onClicked: {
                            composer.toggleBulletList()
                            messageInput.forceActiveFocus()
                        }
                        contentItem: Item {
                            Column {
                                anchors.centerIn: parent
                                spacing: 3.5
                                Repeater {
                                    model: 3
                                    Row {
                                        spacing: 3
                                        Rectangle {
                                            width: 2.5
                                            height: 2.5
                                            radius: 1.25
                                            anchors.verticalCenter: parent.verticalCenter
                                            color: bulletListBtn.active ? "#1d9bd1" : window.palette.windowText
                                            opacity: bulletListBtn.active || bulletListBtn.hovered ? 1.0 : 0.78
                                        }
                                        Rectangle {
                                            width: 10
                                            height: 1.5
                                            radius: 1
                                            anchors.verticalCenter: parent.verticalCenter
                                            color: bulletListBtn.active ? "#1d9bd1" : window.palette.windowText
                                            opacity: bulletListBtn.active || bulletListBtn.hovered ? 1.0 : 0.78
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Divider
                    Rectangle {
                        Layout.preferredWidth: 1
                        Layout.preferredHeight: 16
                        Layout.leftMargin: 4
                        Layout.rightMargin: 4
                        color: window.palette.windowText
                        opacity: 0.18
                    }

                    // Blockquote
                    ComposerToolbarButton {
                        id: blockquoteBtn
                        active: composer.blockquote
                        tooltipText: qsTr("Blockquote (Ctrl+Shift+9)")
                        onClicked: {
                            composer.toggleBlockquote()
                            messageInput.forceActiveFocus()
                        }
                        contentItem: Item {
                            Row {
                                anchors.centerIn: parent
                                spacing: 3
                                Rectangle {
                                    width: 2
                                    height: 12
                                    radius: 1
                                    color: blockquoteBtn.active ? "#1d9bd1" : window.palette.windowText
                                    opacity: blockquoteBtn.active || blockquoteBtn.hovered ? 1.0 : 0.78
                                }
                                Column {
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 3
                                    Rectangle {
                                        width: 10
                                        height: 1.5
                                        radius: 1
                                        color: blockquoteBtn.active ? "#1d9bd1" : window.palette.windowText
                                        opacity: blockquoteBtn.active || blockquoteBtn.hovered ? 1.0 : 0.78
                                    }
                                    Rectangle {
                                        width: 8
                                        height: 1.5
                                        radius: 1
                                        color: blockquoteBtn.active ? "#1d9bd1" : window.palette.windowText
                                        opacity: blockquoteBtn.active || blockquoteBtn.hovered ? 1.0 : 0.78
                                    }
                                    Rectangle {
                                        width: 10
                                        height: 1.5
                                        radius: 1
                                        color: blockquoteBtn.active ? "#1d9bd1" : window.palette.windowText
                                        opacity: blockquoteBtn.active || blockquoteBtn.hovered ? 1.0 : 0.78
                                    }
                                }
                            }
                        }
                    }

                    // Inline code </>
                    ComposerToolbarButton {
                        text: "</>"
                        boldLabel: true
                        active: composer.inlineCode
                        tooltipText: qsTr("Code (Ctrl+Shift+C)")
                        onClicked: {
                            composer.toggleInlineCode()
                            messageInput.forceActiveFocus()
                        }
                    }

                    // Code block
                    ComposerToolbarButton {
                        id: codeBlockBtn
                        active: composer.codeBlock
                        tooltipText: qsTr("Code block (Ctrl+Alt+Shift+C)")
                        onClicked: {
                            composer.toggleCodeBlock()
                            messageInput.forceActiveFocus()
                        }
                        contentItem: Item {
                            Rectangle {
                                anchors.centerIn: parent
                                width: 16
                                height: 14
                                radius: 2
                                color: "transparent"
                                border.width: 1.4
                                border.color: codeBlockBtn.active ? "#1d9bd1" : window.palette.windowText
                                opacity: codeBlockBtn.active || codeBlockBtn.hovered ? 1.0 : 0.78
                                Label {
                                    anchors.centerIn: parent
                                    text: "</>"
                                    font.pixelSize: 8
                                    font.bold: true
                                    color: codeBlockBtn.active ? "#1d9bd1" : window.palette.windowText
                                }
                            }
                        }
                    }

                    // Paragraph break / Horizontal rule
                    ComposerToolbarButton {
                        id: paragraphBtn
                        tooltipText: qsTr("New paragraph")
                        onClicked: {
                            composer.insertParagraphBreak()
                            messageInput.forceActiveFocus()
                        }
                        contentItem: Item {
                            Column {
                                anchors.centerIn: parent
                                spacing: 2.5
                                Rectangle {
                                    width: 12
                                    height: 1.5
                                    radius: 1
                                    color: window.palette.windowText
                                    opacity: paragraphBtn.hovered ? 1.0 : 0.78
                                }
                                Rectangle {
                                    width: 12
                                    height: 4
                                    radius: 1
                                    color: "transparent"
                                    border.width: 1.2
                                    border.color: window.palette.windowText
                                    opacity: paragraphBtn.hovered ? 1.0 : 0.65
                                }
                                Rectangle {
                                    width: 12
                                    height: 1.5
                                    radius: 1
                                    color: window.palette.windowText
                                    opacity: paragraphBtn.hovered ? 1.0 : 0.78
                                }
                            }
                        }
                    }

                    Item { Layout.fillWidth: true }
                }
            }

            // Middle Editable Rich Text Area (auto-growing Flickable)
            Flickable {
                id: editorFlickable
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(200, Math.max(42, messageInput.implicitHeight))
                Layout.leftMargin: composer.accentColor.a > 0 ? 6 : 0
                contentWidth: width
                contentHeight: Math.max(height, messageInput.implicitHeight)
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                ScrollBar.vertical: ModernScrollBar {
                    policy: ScrollBar.AsNeeded
                }

                Label {
                    visible: composer.plainText.length === 0 && messageInput.preeditText.length === 0
                    text: messageInputColumn.placeholder
                    color: window.palette.windowText
                    opacity: 0.48
                    font.pixelSize: messageInput.font.pixelSize
                    anchors.left: parent.left
                    anchors.leftMargin: messageInput.leftPadding
                    anchors.right: parent.right
                    anchors.rightMargin: messageInput.rightPadding
                    anchors.verticalCenter: parent.verticalCenter
                    elide: Text.ElideRight
                    z: 1
                }

                TextArea {
                    id: messageInput
                    width: editorFlickable.width
                    height: Math.max(editorFlickable.height, implicitHeight)
                    textFormat: TextEdit.RichText
                    placeholderText: ""
                    verticalAlignment: lineCount <= 1 ? TextEdit.AlignVCenter : TextEdit.AlignTop
                    selectByMouse: true
                    wrapMode: TextArea.Wrap
                    focus: true
                    persistentSelection: true
                    leftPadding: 12
                    rightPadding: 12
                    topPadding: 11
                    bottomPadding: 11
                    font.pixelSize: Theme.fontSizeLarge
                    background: Item {}

                    property string lastSuggestionText: ""
                    property int lastSuggestionCursor: -1

                    function updateSuggestions() {
                        const plain = composer.plainText
                        if (lastSuggestionText === plain && lastSuggestionCursor === cursorPosition) {
                            return
                        }
                        lastSuggestionText = plain
                        lastSuggestionCursor = cursorPosition
                        nickSuggestions = slackClient.getNickSuggestions(teamRoot.workspaceId, plain, cursorPosition)
                        var selectedNick = nickSuggestions[currentNickSuggestionIndex]
                        var nickPosition = nickSuggestions.indexOf(selectedNick)
                        if (nickPosition > 0) {
                            currentNickSuggestionIndex = nickPosition
                        } else {
                            currentNickSuggestionIndex = 0
                        }

                        if (nickSuggestions.length === 0) {
                            hideNickPopup()
                        }
                    }

                    Connections {
                        target: emojiSelector
                        function onEmojiSelected(emoji) {
                            if (messageInputColumn.enabled && emojiSelector.inputOwner === messageInputColumn && emojiSelector.state === "input" && emojiSelector.callerTeam === teamRoot.workspaceId && emoji !== "") {
                                composer.insertTextAtCursor(emoji)
                                messageInput.forceActiveFocus()
                            }
                        }
                    }

                    onCursorRectangleChanged: {
                        if (cursorRectangle.y < editorFlickable.contentY) {
                            editorFlickable.contentY = Math.max(0, cursorRectangle.y)
                        } else if (cursorRectangle.y + cursorRectangle.height > editorFlickable.contentY + editorFlickable.height) {
                            editorFlickable.contentY = Math.max(0, cursorRectangle.y + cursorRectangle.height - editorFlickable.height)
                        }
                    }

                    Keys.onPressed: function(event) {
                        if (!(event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))
                                && !inputMethodComposing && composer.completeEmoticon(event.text)) {
                            event.accepted = true
                            return
                        }
                        if (event.modifiers & Qt.ControlModifier) {
                            if (event.key === Qt.Key_B) {
                                composer.toggleBold()
                                event.accepted = true
                                return
                            }
                            if (event.key === Qt.Key_I) {
                                composer.toggleItalic()
                                event.accepted = true
                                return
                            }
                            if (event.key === Qt.Key_U) {
                                composer.toggleUnderline()
                                event.accepted = true
                                return
                            }
                            if (event.key === Qt.Key_K) {
                                openLinkPopup()
                                event.accepted = true
                                return
                            }
                            if (event.key === Qt.Key_V && !(event.modifiers & Qt.ShiftModifier)) {
                                const pastedImg = composer.pasteImageFromClipboard()
                                if (pastedImg.length > 0) {
                                    addAttachmentPath(pastedImg)
                                    event.accepted = true
                                    return
                                }
                            }
                            if (event.modifiers & Qt.ShiftModifier) {
                                if (event.key === Qt.Key_X) {
                                    composer.toggleStrikeout()
                                    event.accepted = true
                                    return
                                }
                                if (event.key === Qt.Key_C) {
                                    if (event.modifiers & Qt.AltModifier) {
                                        composer.toggleCodeBlock()
                                    } else {
                                        composer.toggleInlineCode()
                                    }
                                    event.accepted = true
                                    return
                                }
                                if (event.key === Qt.Key_Greater || event.key === Qt.Key_9 || event.key === Qt.Key_ParenLeft) {
                                    composer.toggleBlockquote()
                                    event.accepted = true
                                    return
                                }
                                if (event.key === Qt.Key_7 || event.key === Qt.Key_Ampersand) {
                                    composer.toggleOrderedList()
                                    event.accepted = true
                                    return
                                }
                                if (event.key === Qt.Key_8 || event.key === Qt.Key_Asterisk) {
                                    composer.toggleBulletList()
                                    event.accepted = true
                                    return
                                }
                            }
                        }
                    }

                    function handleReturnKey(event) {
                        if (nickPopupVisible) {
                            insertSuggestion()
                            hideNickPopup()
                            event.accepted = true
                            return
                        }
                        const ctrlPressed = (event.modifiers & Qt.ControlModifier) !== 0
                        const shiftPressed = (event.modifiers & Qt.ShiftModifier) !== 0
                        if (ctrlPressed) {
                            handleSendMessage()
                            event.accepted = true
                            return
                        }
                        if (shiftPressed) {
                            event.accepted = false
                            return
                        }
                        if (composer.handleEnterInStructuredBlock()) {
                            event.accepted = true
                            return
                        }
                        if (messageInputColumn.enterToSend) {
                            handleSendMessage()
                            event.accepted = true
                        } else {
                            event.accepted = false
                        }
                    }

                    Keys.onReturnPressed: function(event) { handleReturnKey(event) }
                    Keys.onEnterPressed: function(event) { handleReturnKey(event) }

                    Keys.onTabPressed: function(event) {
                        if (nickPopupVisible) {
                            currentNickSuggestionIndex = (currentNickSuggestionIndex + 1) % nickSuggestions.length
                        } else {
                            currentNickSuggestionIndex = 0
                            updateSuggestions()
                            if (nickSuggestions.length === 1) {
                                insertSuggestion()
                            } else if (nickSuggestions.length > 1) {
                                showNickPopup()
                            }
                        }
                        event.accepted = true
                    }

                    Keys.onEscapePressed: function(event) {
                        if (nickPopupVisible) {
                            hideNickPopup()
                        } else if (messageInputColumn.updating) {
                            messageInputColumn.updating = false
                            composer.clearDocument()
                        } else {
                            event.accepted = false
                            return
                        }
                        event.accepted = true
                    }

                    Keys.onUpPressed: function(event) {
                        if (nickPopupVisible) {
                            currentNickSuggestionIndex = Math.max(currentNickSuggestionIndex - 1, 0)
                            event.accepted = true
                        } else if (!messageInputColumn.updating && messageInput.length === 0
                                   && pendingAttachments.count === 0 && !messageInput.inputMethodComposing
                                   && event.modifiers === Qt.NoModifier && !event.isAutoRepeat) {
                            editLatestMessage()
                            event.accepted = true
                        } else {
                            event.accepted = false
                        }
                    }

                    Keys.onDownPressed: function(event) {
                        if (nickPopupVisible) {
                            currentNickSuggestionIndex = Math.min(currentNickSuggestionIndex + 1, nickSuggestions.length - 1)
                            event.accepted = true
                        } else {
                            event.accepted = false
                        }
                    }

                    onCursorPositionChanged: {
                        if (nickPopupVisible) {
                            updateSuggestions()
                        }
                    }

                    onTextChanged: {
                        if (activeFocus && length > 0 && !userTypingTimer.running && channelRoot.channel) {
                            slackClient.sendUserTyping(teamRoot.workspaceId, channelRoot.channel.id, messageInputColumn.threadTs)
                            userTypingTimer.start()
                        }
                        if (nickPopupVisible) {
                            updateSuggestions()
                        } else {
                            const plain = composer.plainText
                            if (cursorPosition > 0 && cursorPosition <= plain.length && plain[cursorPosition - 1] === "@") {
                                currentNickSuggestionIndex = 0
                                updateSuggestions()
                                if (nickSuggestions.length > 0) {
                                    showNickPopup()
                                }
                            }
                        }
                    }
                }
            }

            // Pending Attachments Preview Strip (Images, Videos, Files)
            Flickable {
                id: attachmentsStrip
                visible: pendingAttachments.count > 0
                Layout.fillWidth: true
                Layout.preferredHeight: visible ? 68 : 0
                Layout.leftMargin: 10
                Layout.rightMargin: 10
                Layout.bottomMargin: visible ? 4 : 0
                contentWidth: attachmentsRow.implicitWidth
                contentHeight: height
                clip: true

                Row {
                    id: attachmentsRow
                    spacing: 8
                    anchors.verticalCenter: parent.verticalCenter

                    Repeater {
                        model: pendingAttachments
                        delegate: Rectangle {
                            id: attachChip
                            width: model.category === "image" ? 58 : 156
                            height: 58
                            radius: 8
                            color: Qt.rgba(window.palette.windowText.r, window.palette.windowText.g, window.palette.windowText.b, 0.08)
                            border.width: 1
                            border.color: Qt.rgba(window.palette.windowText.r, window.palette.windowText.g, window.palette.windowText.b, 0.16)
                            clip: true

                            // Image thumbnail preview
                            Image {
                                visible: model.category === "image"
                                anchors.fill: parent
                                anchors.margins: 1
                                source: visible ? model.fileUrl : ""
                                sourceSize: Qt.size(116, 116)
                                asynchronous: true
                                fillMode: Image.PreserveAspectCrop
                                smooth: true
                            }

                            // Video or generic file chip
                            RowLayout {
                                visible: model.category !== "image"
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 22
                                spacing: 8

                                Rectangle {
                                    Layout.preferredWidth: 34
                                    Layout.preferredHeight: 34
                                    radius: 6
                                    color: model.category === "video"
                                           ? Qt.rgba(0.114, 0.608, 0.820, 0.25)
                                           : Qt.rgba(window.palette.windowText.r, window.palette.windowText.g, window.palette.windowText.b, 0.12)
                                    Label {
                                        anchors.centerIn: parent
                                        text: model.category === "video" ? "▶" : "📄"
                                        font.pixelSize: model.category === "video" ? 14 : 16
                                        color: model.category === "video" ? "#1d9bd1" : window.palette.windowText
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1
                                    Label {
                                        Layout.fillWidth: true
                                        text: model.fileName
                                        font.pixelSize: 12
                                        font.weight: Font.Medium
                                        elide: Text.ElideMiddle
                                    }
                                    Label {
                                        text: model.category === "video" ? qsTr("Video") : qsTr("File")
                                        font.pixelSize: 10
                                        opacity: 0.65
                                    }
                                }
                            }

                            // Remove button
                            AbstractButton {
                                anchors.top: parent.top
                                anchors.right: parent.right
                                anchors.margins: 3
                                width: 18
                                height: 18
                                hoverEnabled: true
                                onClicked: pendingAttachments.remove(index)
                                background: Rectangle {
                                    radius: 9
                                    color: parent.hovered ? "#e01e5a" : Qt.rgba(0, 0, 0, 0.68)
                                }
                                contentItem: Label {
                                    text: "✕"
                                    font.pixelSize: 10
                                    color: "white"
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                            }
                        }
                    }
                }
            }

            // Bottom Action Toolbar (Slack layout)
            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                Layout.leftMargin: 8
                Layout.rightMargin: 8
                spacing: 2

                // + circular attach button
                ComposerToolbarButton {
                    id: plusButton
                    circular: true
                    text: "+"
                    tooltipText: qsTr("Attach image, video, or file")
                    onClicked: attachMenu.open()

                    Menu {
                        id: attachMenu
                        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside | Popup.CloseMultiple
                        y: -implicitHeight - 4
                        MenuItem {
                            text: qsTr("Attach image...")
                            onTriggered: imageFileDialog.open()
                        }
                        MenuItem {
                            text: qsTr("Attach video...")
                            onTriggered: videoFileDialog.open()
                        }
                        MenuItem {
                            text: qsTr("Attach file...")
                            onTriggered: anyFileDialog.open()
                        }
                        MenuSeparator {}
                        MenuItem {
                            text: qsTr("Insert link...")
                            onTriggered: openLinkPopup()
                        }
                        MenuItem {
                            text: qsTr("Insert horizontal divider")
                            onTriggered: {
                                composer.insertDivider()
                                messageInput.forceActiveFocus()
                            }
                        }
                    }
                }

                // Aa formatting toolbar toggle
                ComposerToolbarButton {
                    text: "Aa"
                    underlineLabel: messageInputColumn.showFormattingBar
                    active: messageInputColumn.showFormattingBar
                    tooltipText: messageInputColumn.showFormattingBar
                                 ? qsTr("Hide formatting toolbar")
                                 : qsTr("Show formatting toolbar")
                    onClicked: {
                        messageInputColumn.showFormattingBar = !messageInputColumn.showFormattingBar
                        messageInput.forceActiveFocus()
                    }
                }

                // Emoji picker button
                ComposerToolbarButton {
                    id: emojiButton
                    tooltipText: qsTr("Emoji")
                    onClicked: {
                        var pt = mapToItem(teamsSwipe, 0, 0)
                        emojiSelector.x = pt.x
                        emojiSelector.y = pt.y - emojiSelector.height
                        emojiSelector.inputOwner = messageInputColumn
                        emojiSelector.state = "input"
                        emojiSelector.callerTeam = teamRoot.workspaceId
                        emojiSelector.open()
                    }
                    contentItem: Canvas {
                        anchors.fill: parent
                        property color strokeColor: emojiButton.palette.windowText
                        property real strokeAlpha: emojiButton.hovered ? 1.0 : 0.78
                        onStrokeColorChanged: requestPaint()
                        onStrokeAlphaChanged: requestPaint()
                        onPaint: {
                            var ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)
                            ctx.save()
                            ctx.globalAlpha = strokeAlpha
                            ctx.strokeStyle = strokeColor
                            ctx.fillStyle = strokeColor
                            ctx.lineWidth = 1.4
                            var cx = width / 2
                            var cy = height / 2
                            ctx.beginPath()
                            ctx.arc(cx, cy, 7.2, 0, Math.PI * 2)
                            ctx.stroke()
                            ctx.beginPath()
                            ctx.arc(cx - 2.4, cy - 1.5, 1.0, 0, Math.PI * 2)
                            ctx.arc(cx + 2.4, cy - 1.5, 1.0, 0, Math.PI * 2)
                            ctx.fill()
                            ctx.beginPath()
                            ctx.arc(cx, cy + 0.5, 3.6, 0.2 * Math.PI, 0.8 * Math.PI)
                            ctx.stroke()
                            ctx.restore()
                        }
                    }
                }

                // @ mention button
                ComposerToolbarButton {
                    text: "@"
                    tooltipText: qsTr("Mention someone")
                    onClicked: {
                        composer.insertTextAtCursor("@")
                        messageInput.forceActiveFocus()
                        messageInput.updateSuggestions()
                        if (nickSuggestions.length > 0) {
                            showNickPopup()
                        }
                    }
                }

                // Divider
                Rectangle {
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: 16
                    Layout.leftMargin: 4
                    Layout.rightMargin: 4
                    color: window.palette.windowText
                    opacity: 0.18
                }

                // Video attach button (camera icon)
                ComposerToolbarButton {
                    id: videoBtn
                    tooltipText: qsTr("Attach video")
                    onClicked: videoFileDialog.open()
                    contentItem: Canvas {
                        anchors.fill: parent
                        property color strokeColor: videoBtn.palette.windowText
                        property real strokeAlpha: videoBtn.hovered ? 1.0 : 0.78
                        onStrokeColorChanged: requestPaint()
                        onStrokeAlphaChanged: requestPaint()
                        onPaint: {
                            var ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)
                            ctx.save()
                            ctx.globalAlpha = strokeAlpha
                            ctx.strokeStyle = strokeColor
                            ctx.lineWidth = 1.4
                            ctx.lineJoin = "round"
                            var cx = width / 2
                            var cy = height / 2
                            ctx.beginPath()
                            ctx.roundedRect(cx - 7.5, cy - 4.5, 10.5, 9, 2, 2)
                            ctx.stroke()
                            ctx.beginPath()
                            ctx.moveTo(cx + 3.2, cy - 1.5)
                            ctx.lineTo(cx + 7.5, cy - 4)
                            ctx.lineTo(cx + 7.5, cy + 4)
                            ctx.lineTo(cx + 3.2, cy + 1.5)
                            ctx.closePath()
                            ctx.stroke()
                            ctx.restore()
                        }
                    }
                }

                // Image attach button (photo frame icon)
                ComposerToolbarButton {
                    id: imageBtn
                    tooltipText: qsTr("Attach image")
                    onClicked: imageFileDialog.open()
                    contentItem: Canvas {
                        anchors.fill: parent
                        property color strokeColor: imageBtn.palette.windowText
                        property real strokeAlpha: imageBtn.hovered ? 1.0 : 0.78
                        onStrokeColorChanged: requestPaint()
                        onStrokeAlphaChanged: requestPaint()
                        onPaint: {
                            var ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)
                            ctx.save()
                            ctx.globalAlpha = strokeAlpha
                            ctx.strokeStyle = strokeColor
                            ctx.fillStyle = strokeColor
                            ctx.lineWidth = 1.4
                            ctx.lineJoin = "round"
                            var cx = width / 2
                            var cy = height / 2
                            ctx.beginPath()
                            ctx.roundedRect(cx - 7, cy - 5.5, 14, 11, 2, 2)
                            ctx.stroke()
                            ctx.beginPath()
                            ctx.arc(cx - 3.2, cy - 2, 1.3, 0, Math.PI * 2)
                            ctx.fill()
                            ctx.beginPath()
                            ctx.moveTo(cx - 6, cy + 4)
                            ctx.lineTo(cx - 1.5, cy + 0.5)
                            ctx.lineTo(cx + 1.5, cy + 2.8)
                            ctx.lineTo(cx + 4, cy + 0.2)
                            ctx.lineTo(cx + 6, cy + 4)
                            ctx.stroke()
                            ctx.restore()
                        }
                    }
                }

                // Divider
                Rectangle {
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: 16
                    Layout.leftMargin: 4
                    Layout.rightMargin: 4
                    color: window.palette.windowText
                    opacity: 0.18
                }

                // Slash / Quick commands button [/]
                ComposerToolbarButton {
                    id: slashBtn
                    tooltipText: qsTr("Quick shortcuts & commands")
                    onClicked: quickCommandsMenu.open()
                    contentItem: Item {
                        Rectangle {
                            anchors.centerIn: parent
                            width: 15
                            height: 15
                            radius: 3
                            color: "transparent"
                            border.width: 1.4
                            border.color: window.palette.windowText
                            opacity: slashBtn.hovered ? 1.0 : 0.78
                            Label {
                                anchors.centerIn: parent
                                text: "/"
                                font.pixelSize: 11
                                font.bold: true
                                color: window.palette.windowText
                            }
                        }
                    }

                    Menu {
                        id: quickCommandsMenu
                        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside | Popup.CloseMultiple
                        y: -implicitHeight - 4
                        MenuItem {
                            text: qsTr("/me action message")
                            onTriggered: {
                                composer.insertTextAtCursor("/me ")
                                messageInput.forceActiveFocus()
                            }
                        }
                        MenuItem {
                            text: qsTr("Shrug  ¯\\_(ツ)_/¯")
                            onTriggered: {
                                composer.insertTextAtCursor("¯\\_(ツ)_/¯")
                                messageInput.forceActiveFocus()
                            }
                        }
                        MenuSeparator {}
                        MenuItem {
                            text: qsTr("Code block")
                            onTriggered: {
                                composer.toggleCodeBlock()
                                messageInput.forceActiveFocus()
                            }
                        }
                        MenuItem {
                            text: qsTr("Blockquote")
                            onTriggered: {
                                composer.toggleBlockquote()
                                messageInput.forceActiveFocus()
                            }
                        }
                        MenuItem {
                            text: qsTr("Paragraph, fonts & colors...")
                            onTriggered: {
                                textStylePopup.x = Math.max(4, Math.min(composerCard.width - textStylePopup.width - 4, 80))
                                textStylePopup.y = -textStylePopup.implicitHeight - 6
                                textStylePopup.open()
                            }
                        }
                        MenuItem {
                            text: qsTr("Clear formatting")
                            onTriggered: {
                                composer.clearFormatting()
                                messageInput.forceActiveFocus()
                            }
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                // Slack-style Send Split Button
                Rectangle {
                    Layout.preferredHeight: 32
                    Layout.preferredWidth: sendRow.implicitWidth
                    radius: 6
                    color: messageInputColumn.hasContent
                           ? (sendBtn.hovered ? "#148567" : "#007a5a")
                           : (Theme.dark(window.palette) ? "#3a3c40" : "#dadce0")

                    RowLayout {
                        id: sendRow
                        anchors.fill: parent
                        spacing: 0

                        AbstractButton {
                            id: sendBtn
                            implicitWidth: 34
                            implicitHeight: 32
                            enabled: messageInputColumn.hasContent
                            hoverEnabled: true
                            focusPolicy: Qt.NoFocus
                            ToolTip.visible: hovered
                            ToolTip.delay: 450
                            ToolTip.text: messageInputColumn.updating
                                          ? qsTr("Save changes")
                                          : (messageInputColumn.enterToSend ? qsTr("Send (Enter)") : qsTr("Send (Ctrl+Enter)"))
                            onClicked: handleSendMessage()

                            HoverHandler {
                                enabled: sendBtn.enabled
                                cursorShape: Qt.PointingHandCursor
                            }

                            background: Item {}
                            contentItem: Canvas {
                                anchors.fill: parent
                                property color iconColor: messageInputColumn.hasContent ? "white" : window.palette.windowText
                                property real iconAlpha: messageInputColumn.hasContent ? 1.0 : 0.35
                                onIconColorChanged: requestPaint()
                                onIconAlphaChanged: requestPaint()
                                onPaint: {
                                    var ctx = getContext("2d")
                                    ctx.clearRect(0, 0, width, height)
                                    ctx.save()
                                    ctx.globalAlpha = iconAlpha
                                    ctx.fillStyle = iconColor
                                    var cx = width / 2
                                    var cy = height / 2
                                    ctx.beginPath()
                                    ctx.moveTo(cx - 6, cy - 6)
                                    ctx.lineTo(cx + 7, cy)
                                    ctx.lineTo(cx - 6, cy + 6)
                                    ctx.lineTo(cx - 3.5, cy + 0.8)
                                    ctx.lineTo(cx + 2, cy)
                                    ctx.lineTo(cx - 3.5, cy - 0.8)
                                    ctx.closePath()
                                    ctx.fill()
                                    ctx.restore()
                                }
                            }
                        }

                        Rectangle {
                            Layout.preferredWidth: 1
                            Layout.preferredHeight: 16
                            color: messageInputColumn.hasContent ? Qt.rgba(1, 1, 1, 0.25) : window.palette.windowText
                            opacity: messageInputColumn.hasContent ? 1.0 : 0.16
                        }

                        AbstractButton {
                            id: sendOptionsBtn
                            implicitWidth: 22
                            implicitHeight: 32
                            hoverEnabled: true
                            focusPolicy: Qt.NoFocus
                            ToolTip.visible: hovered
                            ToolTip.delay: 450
                            ToolTip.text: qsTr("Send options")
                            onClicked: sendOptionsMenu.open()

                            HoverHandler {
                                cursorShape: Qt.PointingHandCursor
                            }

                            background: Rectangle {
                                radius: 4
                                color: sendOptionsBtn.hovered
                                       ? (messageInputColumn.hasContent
                                          ? Qt.rgba(1, 1, 1, 0.15)
                                          : Qt.rgba(window.palette.windowText.r, window.palette.windowText.g, window.palette.windowText.b, 0.10))
                                       : "transparent"
                            }

                            contentItem: Label {
                                text: "▾"
                                font.pixelSize: 11
                                color: messageInputColumn.hasContent ? "white" : window.palette.windowText
                                opacity: messageInputColumn.hasContent ? 0.92 : 0.55
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }

                            Menu {
                                id: sendOptionsMenu
                                closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside | Popup.CloseMultiple
                                y: -implicitHeight - 4
                                MenuItem {
                                    text: qsTr("Enter sends message")
                                    checkable: true
                                    checked: messageInputColumn.enterToSend
                                    onTriggered: messageInputColumn.enterToSend = true
                                }
                                MenuItem {
                                    text: qsTr("Ctrl+Enter sends message")
                                    checkable: true
                                    checked: !messageInputColumn.enterToSend
                                    onTriggered: messageInputColumn.enterToSend = false
                                }
                            }
                        }
                    }
                }
            }
        }

        // Drag-and-drop images, videos, and files directly onto the composer
        DropArea {
            id: dropArea
            anchors.fill: parent
            onEntered: function(drag) {
                if (drag.hasUrls) {
                    drag.acceptProposedAction()
                }
            }
            onDropped: function(drop) {
                if (drop.hasUrls) {
                    for (var i = 0; i < drop.urls.length; ++i) {
                        addAttachmentPath(drop.urls[i])
                    }
                    drop.acceptProposedAction()
                    messageInput.forceActiveFocus()
                }
            }
        }
    }
}
