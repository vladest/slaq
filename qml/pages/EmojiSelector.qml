import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SlaqQmlModels 1.0

import ".."
import "../components"

Popup {
    id: emojiPopup
    width: Theme.headerSize * 11
    height: 460
    padding: 0
    clip: true

    property string state: ""
    property Item inputOwner: null
    property string callerTeam: ""
    property int selectedCategory: EmojiInfo.EmojiCategorySmileys
    property string selectedCategoryName: qsTr("Smileys")
    property string hoveredShortName: ""
    property string hoveredName: ""
    property var currentEmojis: []

    signal emojiSelected(string emoji)
    property alias emojiPage: emojiPage

    function activeTeamId() {
        return callerTeam.length > 0 ? callerTeam : navigationState.teamId
    }

    function refreshModel() {
        if (!imagesCache.databaseLoaded) {
            currentEmojis = []
            return
        }
        var team = activeTeamId()
        var q = searchField.text.trim()
        if (q.length > 0) {
            currentEmojis = imagesCache.searchEmojis(q, team)
        } else {
            currentEmojis = imagesCache.getEmojisByCategory(selectedCategory, team)
        }
        emojiGridView.positionViewAtBeginning()
    }

    function selectEmoji(einfo) {
        if (!einfo) {
            return
        }
        var shortName = einfo.shortNames && einfo.shortNames.length > 0 ? einfo.shortNames[0] : einfo.name
        var isCustom = (einfo.imagesExist & EmojiInfo.ImageSlackTeam) !== 0
        var value = (!isCustom && einfo.unified !== "") ? einfo.unified : (":" + shortName + ":")
        emojiSelected(value)
        if (shortName.length > 0) {
            imagesCache.addLastUsedEmoji(activeTeamId(), shortName)
        }
        emojiPopup.close()
    }

    onAboutToShow: {
        // Clamp popup within parent window bounds if available
        if (parent) {
            if (x + width > parent.width) {
                x = Math.max(0, parent.width - width)
            }
            if (x < 0) {
                x = 0
            }
            if (y + height > parent.height) {
                y = Math.max(0, parent.height - height)
            }
            if (y < 0) {
                y = 0
            }
        }
        hoveredShortName = ""
        hoveredName = ""
        searchField.text = ""
        lastUsed.model = imagesCache.getLastUsedEmojisModel(activeTeamId())
        refreshModel()
        searchField.forceActiveFocus()
    }

    onAboutToHide: {
        emojiSelected("")
    }

    Connections {
        target: imagesCache
        function onEmojisDatabaseReaded() {
            if (emojiPopup.opened) {
                emojiPopup.refreshModel()
            }
        }

        function onEmojisUpdated() {
            if (emojiPopup.opened) {
                emojiPopup.refreshModel()
            }
        }
    }

    Page {
        id: emojiPage
        anchors.fill: parent

        header: ToolBar {
            background: Rectangle {
                color: palette.window
                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: palette.mid
                }
            }
            RowLayout {
                anchors.fill: parent
                spacing: 0
                Repeater {
                    id: categoriesTabRepeater
                    model: emojiCategoriesModel
                    EmojiToolButton {
                        id: catBtn
                        text: unicode
                        visible: isVisible
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        highlighted: searchField.text.trim().length === 0 && emojiPopup.selectedCategory === Number(category)
                        onClicked: {
                            searchField.text = ""
                            emojiPopup.selectedCategory = Number(category)
                            emojiPopup.selectedCategoryName = visibleName
                            emojiPopup.refreshModel()
                        }
                        hoverEnabled: true
                        ToolTip.delay: 300
                        ToolTip.text: visibleName
                        ToolTip.timeout: 2000
                        ToolTip.visible: hovered

                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            height: 2
                            color: palette.highlight
                            visible: catBtn.highlighted
                        }
                    }
                }
            }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 6
            spacing: 6

            RowLayout {
                Layout.fillWidth: true
                spacing: 4

                TextField {
                    id: searchField
                    Layout.fillWidth: true
                    placeholderText: qsTr("Search emojis...")
                    selectByMouse: true
                    onTextChanged: emojiPopup.refreshModel()
                    Keys.onEscapePressed: {
                        if (text.length > 0) {
                            text = ""
                        } else {
                            emojiPopup.close()
                        }
                    }
                }

                ToolButton {
                    text: "✕"
                    visible: searchField.text.length > 0
                    onClicked: {
                        searchField.text = ""
                        searchField.forceActiveFocus()
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                visible: searchField.text.trim().length === 0 && lastUsed.count > 0

                Label {
                    text: qsTr("Frequently used")
                    font.pixelSize: 12
                    opacity: 0.7
                }

                EmojisGrid {
                    id: lastUsed
                    Layout.fillWidth: true
                    onEmojiHovered: function(shortName, name) {
                        emojiPopup.hoveredShortName = shortName
                        emojiPopup.hoveredName = name
                    }
                    onEmojiActivated: function(einfo) {
                        emojiPopup.selectEmoji(einfo)
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                text: searchField.text.trim().length > 0
                      ? qsTr("Search results (%1)").arg(emojiPopup.currentEmojis.length)
                      : qsTr("%1 (%2)").arg(emojiPopup.selectedCategoryName).arg(emojiPopup.currentEmojis.length)
                font.pixelSize: 13
                font.bold: true
                opacity: 0.85
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                GridView {
                    id: emojiGridView
                    anchors.fill: parent
                    clip: true
                    cellWidth: Theme.headerSize
                    cellHeight: Theme.headerSize
                    model: emojiPopup.currentEmojis
                    ScrollBar.vertical: ModernScrollBar {}

                    delegate: Rectangle {
                        id: cellRect
                        required property var modelData
                        readonly property var einfo: modelData
                        readonly property bool isCustom: einfo != null && (einfo.imagesExist & EmojiInfo.ImageSlackTeam) !== 0
                        readonly property string primaryShortName: (einfo != null && einfo.shortNames && einfo.shortNames.length > 0)
                                                                   ? einfo.shortNames[0] : ""

                        width: emojiGridView.cellWidth
                        height: emojiGridView.cellHeight
                        color: cellMouse.containsMouse ? palette.midlight : "transparent"
                        radius: 4

                        Image {
                            anchors.fill: parent
                            anchors.margins: 3
                            visible: cellRect.isCustom
                            smooth: true
                            cache: true
                            fillMode: Image.PreserveAspectFit
                            source: cellRect.isCustom && cellRect.primaryShortName.length > 0
                                    ? "image://emoji/" + cellRect.primaryShortName : ""
                        }

                        Label {
                            visible: !cellRect.isCustom
                            anchors.fill: parent
                            text: cellRect.einfo != null ? cellRect.einfo.unified : ""
                            font.family: imagesCache.emojiFontFamily
                            font.pixelSize: Theme.headerSize - 6
                            renderType: Text.QtRendering
                            verticalAlignment: Text.AlignVCenter
                            horizontalAlignment: Text.AlignHCenter
                        }

                        MouseArea {
                            id: cellMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            onEntered: {
                                emojiPopup.hoveredShortName = cellRect.primaryShortName
                                emojiPopup.hoveredName = cellRect.einfo != null ? cellRect.einfo.name : ""
                            }
                            onExited: {
                                if (emojiPopup.hoveredShortName === cellRect.primaryShortName) {
                                    emojiPopup.hoveredShortName = ""
                                    emojiPopup.hoveredName = ""
                                }
                            }
                            onClicked: {
                                emojiPopup.selectEmoji(cellRect.einfo)
                            }
                        }
                    }
                }

                Label {
                    anchors.centerIn: parent
                    visible: emojiPopup.currentEmojis.length === 0
                    opacity: 0.6
                    text: !imagesCache.databaseLoaded
                          ? qsTr("Loading emojis...")
                          : (searchField.text.trim().length > 0
                             ? qsTr("No matching emojis")
                             : (emojiPopup.selectedCategory === EmojiInfo.EmojiCategoryCustom
                                ? qsTr("No custom emojis in this workspace")
                                : qsTr("No emojis in this category")))
                }
            }
        }

        footer: Rectangle {
            implicitHeight: 28
            color: palette.window
            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: 1
                color: palette.mid
            }
            Label {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
                font.pixelSize: 12
                opacity: 0.8
                text: emojiPopup.hoveredShortName.length > 0
                      ? (":" + emojiPopup.hoveredShortName + ":"
                         + (emojiPopup.hoveredName.length > 0 && emojiPopup.hoveredName.toLowerCase() !== emojiPopup.hoveredShortName.toLowerCase()
                            ? "  —  " + emojiPopup.hoveredName : ""))
                      : qsTr("Unicode & workspace custom emojis")
            }
        }
    }
}
