import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import SortFilterProxyModel 0.2 as SFPM
import com.iskrembilen 1.0

import ".."

ColumnLayout {
    RowLayout {
        Layout.fillWidth: true
        TextField {
            id: newChName
            Layout.fillWidth: true
            placeholderText: qsTr("New channel name..")
        }
        CheckBox {
            id: newChIsPrivate
            enabled: newChName.text.length > 0
            text: qsTr("Private")
        }
    }
    Button {
        Layout.fillWidth: true
        enabled: newChName.text.length > 0
        text: qsTr("Create channel")
        onClicked: {
            slackClient.createChat(teamRoot.workspaceId, newChName.text, newChIsPrivate.checked)
        }
    }

    ListView {
        id: listView
        Layout.fillWidth: true
        Layout.fillHeight: true

        Component.onCompleted: {
            slackClient.loadBrowseableChannels(teamRoot.workspaceId)
        }

        SFPM.SortFilterProxyModel {
            id: proxyModel
            sourceModel: slackClient.chatsModel(teamRoot.workspaceId)
            sorters: SFPM.StringSorter {
                roleName: "Name"
                caseSensitivity: Qt.CaseInsensitive
                ascendingOrder: true
            }
            filters: SFPM.AllOf {
                SFPM.ValueFilter {
                    roleName: "IsOpen"
                    value: false
                }
                SFPM.ValueFilter {
                    roleName: "Type"
                    value: ChatsModel.Channel
                }
                SFPM.RegExpFilter {
                    roleName: "Name"
                    pattern: chatSelect.searchInput.text
                    syntax: SFPM.RegExpFilter.FixedString
                    caseSensitivity: Qt.CaseInsensitive
                    enabled: chatSelect.searchInput.text.length > 0
                }
            }
        }

        ScrollBar.vertical: ModernScrollBar { }

        interactive: true
        clip: true
        model: proxyModel

        delegate: ItemDelegate {
            id: delegate
            text: model.Name
            spacing: Theme.paddingSmall
            icon.color: "transparent"
            icon.source: model.PresenceIcon
            width: listView.width

            onClicked: {
                slackClient.joinChannel(teamRoot.workspaceId, model.Id)
                teamRoot.chatSelect.close()
            }
        }
    }
}