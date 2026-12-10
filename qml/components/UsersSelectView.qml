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
            width: usersListView.width
            padding: 4
            leftPadding: 8
            rightPadding: 8
            spacing: 8

            indicator: null
            contentItem: RowLayout {
                spacing: delegate.spacing
                UserPresenceAvatar { user: UserObject }
                Label {
                    Layout.fillWidth: true
                    text: delegate.text
                    elide: Text.ElideRight
                }
                Label {
                    opacity: delegate.checked ? 1 : 0
                    text: "✓"
                }
            }
            onClicked: {
                proxyModel.sourceModel.setSelected(proxyModel.mapToSource(index))
            }
        }
    }
}
