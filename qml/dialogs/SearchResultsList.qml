import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ".."
import "../pages"
import "../components"

PanelDrawer {
    id: searchResultsDialog

    y: Theme.paddingMedium
    bottomMargin: Theme.paddingMedium

    edge: Qt.RightEdge
    width: 0.6 * window.width
    height: window.height - Theme.paddingMedium
    property string resultTeamId: ""
    property string searchQuery: ""
    property int searchScope: 0
    property int currentPage: -1
    property int totalPages: -1
    property int totalCount: 0
    property bool stillLoading: false

    readonly property var scopeOptions: [
        { value: 0, label: qsTr("Current workspace"), enabled: true },
        { value: 1, label: qsTr("All workspaces"), enabled: true },
        { value: 2, label: qsTr("Current channel"), enabled: navigationState.currentChannelId.length > 0 },
        { value: 3, label: qsTr("DMs"), enabled: true }
    ]

    Connections {
        target: slackClient
        function onSearchResultsReady(query, page, pages, teamId, scope, totalCount, stillLoading) {
            if (scope !== 1 && teamId !== navigationState.teamId) return
            searchResultsDialog.resultTeamId = teamId
            searchResultsDialog.searchQuery = query
            searchResultsDialog.searchScope = scope
            searchResultsDialog.currentPage = page
            searchResultsDialog.totalPages = pages
            searchResultsDialog.totalCount = totalCount
            searchResultsDialog.stillLoading = stillLoading
            searchResultsDialog.open()
            busy.visible = stillLoading
        }
        function onChannelOpenRequested(teamId, channel) {
            searchResultsDialog.close()
        }
        function onMessageJumpRequested(teamId, channel, messageTs, threadTs) {
            searchResultsDialog.close()
        }
        function onWorkspaceSwitchRequested(teamId) {
            searchResultsDialog.close()
        }
        function onSearchStarted() {
            searchResultsDialog.stillLoading = true
            busy.visible = true
            searchResultsDialog.open()
        }
    }

    Connections {
        target: navigationState
        function onTeamChanged() {
            searchResultsDialog.close()
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.paddingSmall
        spacing: Theme.paddingSmall

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.paddingSmall

            Label {
                Layout.fillWidth: true
                font.bold: true
                font.pixelSize: Theme.fontSizeHuge
                elide: Text.ElideRight
                text: qsTr("Search results for: %1").arg(searchResultsDialog.searchQuery)
            }

            Label {
                font.pixelSize: Theme.fontSizeSmall
                color: Theme.muted(searchResultsDialog.palette)
                text: busy.visible
                      ? qsTr("Searching…")
                      : (searchResultsDialog.totalCount > 0
                         ? qsTr("%1 results").arg(searchResultsDialog.totalCount)
                         : "")
            }
        }

        Flow {
            Layout.fillWidth: true
            spacing: 6

            Repeater {
                model: searchResultsDialog.scopeOptions
                delegate: AbstractButton {
                    id: scopePill
                    required property var modelData
                    readonly property bool selected: searchResultsDialog.searchScope === modelData.value
                    enabled: modelData.enabled
                    hoverEnabled: true
                    padding: 0
                    implicitWidth: pillLabel.implicitWidth + 18
                    implicitHeight: 26

                    background: Rectangle {
                        radius: 13
                        color: scopePill.selected
                               ? Qt.alpha(searchResultsDialog.palette.highlight, 0.24)
                               : (scopePill.hovered ? Qt.alpha(searchResultsDialog.palette.windowText, 0.1)
                                                    : Qt.alpha(searchResultsDialog.palette.windowText, 0.05))
                        border.width: 1
                        border.color: scopePill.selected
                                      ? searchResultsDialog.palette.highlight
                                      : Theme.divider(searchResultsDialog.palette)
                    }

                    contentItem: Label {
                        id: pillLabel
                        text: scopePill.modelData.label
                        font.pixelSize: 12
                        font.weight: scopePill.selected ? Font.DemiBold : Font.Normal
                        color: scopePill.selected
                               ? searchResultsDialog.palette.highlight
                               : searchResultsDialog.palette.windowText
                        opacity: scopePill.enabled ? 1.0 : 0.45
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }

                    onClicked: {
                        if (searchResultsDialog.searchQuery.length > 0) {
                            slackClient.searchMessagesWithScope(navigationState.teamId,
                                                                searchResultsDialog.searchQuery,
                                                                scopePill.modelData.value,
                                                                navigationState.currentChannelId)
                        } else {
                            slackClient.searchScope = scopePill.modelData.value
                        }
                    }
                }
            }
        }

        ListView {
            id: listView
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: slackClient.searchResultsModel
            ScrollBar.vertical: ModernScrollBar {}
            verticalLayoutDirection: ListView.BottomToTop
            clip: true
            spacing: Theme.paddingMedium
            delegate: MessageListItem {
                width: listView.width - listView.ScrollBar.vertical.width
                isSearchResult: true
                messageWorkspaceId: (model.MessageTeamId && model.MessageTeamId.length > 0)
                                    ? model.MessageTeamId
                                    : searchResultsDialog.resultTeamId
            }

            Label {
                anchors.centerIn: parent
                visible: !busy.visible && listView.count === 0 && searchResultsDialog.searchQuery.length > 0
                text: qsTr("No messages found")
                font.pixelSize: Theme.fontSizeMedium
                color: Theme.muted(searchResultsDialog.palette)
            }

            BusyIndicator {
                id: busy
                z: listView.z + 10
                anchors.centerIn: parent
                visible: false
                running: visible && searchResultsDialog.opened
            }
        }
    }
}
