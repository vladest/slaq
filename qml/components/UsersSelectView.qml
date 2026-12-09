import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import com.iskrembilen 1.0
import SortFilterProxyModel 0.2 as SFPM

import ".."


ColumnLayout {
    anchors.margins: 5
    Component.onCompleted: {
        proxyModel.sourceModel = slackClient.usersModel(teamRoot.workspaceId)
        usersListView.model = proxyModel
        proxyModel.sourceModel.clearSelections()
        proxyModel.sorters = userSorter
        proxyModel.filters = filter
    }

    SFPM.SortFilterProxyModel {
        id: proxyModel
    }

    property var userSorter: SFPM.StringSorter {
        roleName: "UserName"
        caseSensitivity: Qt.CaseInsensitive
        ascendingOrder: true
    }
    property var fullNameSorter: SFPM.StringSorter {
        roleName: "FullName"
        caseSensitivity: Qt.CaseInsensitive
        ascendingOrder: true
    }

    property var filter: SFPM.AnyOf {
        enabled: chatSelect.searchInput.text.length > 0
        SFPM.RegExpFilter {
            roleName: "FullName"
            pattern: chatSelect.searchInput.text
            syntax: SFPM.RegExpFilter.FixedString
            caseSensitivity: Qt.CaseInsensitive
        }
        SFPM.RegExpFilter {
            roleName: "UserName"
            pattern: chatSelect.searchInput.text
            syntax: SFPM.RegExpFilter.FixedString
            caseSensitivity: Qt.CaseInsensitive
        }
    }

    ButtonGroup {
        id: tabPositionGroup
    }

    GroupBox {
        id: sortGroup
        title: qsTr("Sort by")
        padding: 2
        Layout.margins: 5
        Layout.fillWidth: true
        RowLayout {
            Layout.fillWidth: true
            RadioButton {
                id: userSortButton
                text: qsTr("User")
                Layout.fillWidth: true
                checked: true
                ButtonGroup.group: tabPositionGroup
                onClicked: proxyModel.sorters = userSorter
            }
            RadioButton {
                id: fullNameSortButton
                text: qsTr("Full name")
                Layout.fillWidth: true
                ButtonGroup.group: tabPositionGroup
                onClicked: proxyModel.sorters = fullNameSorter
            }
        }
    }


    RowLayout {
        Layout.fillWidth: true
        Layout.margins: 5
        Button {
            id: joinButton
            Layout.fillWidth: true
            text: qsTr("Join selected")
            enabled: proxyModel.sourceModel.selected
            onClicked: {
                slackClient.openChat(teamRoot.workspaceId, proxyModel.sourceModel.selectedUserIds())
                proxyModel.sourceModel.clearSelections()
                teamRoot.chatSelect.close()
            }
        }
        Button {
            id: clearButton
            Layout.fillWidth: true
            text: qsTr("Clear")
            enabled: proxyModel.sourceModel.selected
            onClicked: {
                proxyModel.sourceModel.clearSelections()
            }
        }
    }

    ListView {
        id: usersListView
        Layout.fillWidth: true
        Layout.fillHeight: true

        property bool channelAddMode: false
        ScrollBar.vertical: ModernScrollBar { }

        interactive: true
        clip: true

        delegate: CheckDelegate {
            id: delegate
            implicitHeight: Theme.itemSize
            text: UserObject.username + " ( "+ UserObject.fullName +" )"
            checkState: UserObject.selected ? Qt.Checked : Qt.Unchecked
            indicator: Item {
                implicitWidth: Theme.itemSize
                implicitHeight: Theme.itemSize
                x: delegate.width - width - delegate.rightPadding
                visible: delegate.checked
                y: delegate.topPadding + delegate.availableHeight / 2 - height / 2
                EmojiButton {
                    background: Item {}
                    anchors.centerIn: parent
                    font.pixelSize: Theme.itemSize/2
                    text: "🗸"
                }
            }

            spacing: Theme.paddingMedium
            padding: delegate.height/2 + Theme.paddingMedium
            icon.color: "transparent"
            icon.source: UserObject != null && UserObject.avatarUrl.toString().length > 0 ? "image://emoji/slack/" + UserObject.avatarUrl : ""
            width: usersListView.width
            Image {
                id: image
                anchors.verticalCenter: parent.verticalCenter
                anchors.left: parent.left
                sourceSize: Qt.size(delegate.height/2, delegate.height/2)
                source: {
                    var presence = UserObject.presence
                    if (presence == User.Away) {
                        return "qrc:/icons/away-icon.png";
                    } else if (presence == User.Dnd) {
                        return "qrc:/icons/dnd-icon.png";
                    } else if (presence == User.Active) {
                        return "qrc:/icons/active-icon.png";
                    }
                    return "qrc:/icons/offline-icon.png";
                }
            }

            onClicked: {
                proxyModel.sourceModel.setSelected(proxyModel.mapToSource(index))
            }
        }
    }
}
