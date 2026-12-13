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
    property int currentPage: -1
    property int totalPages: -1

    Connections {
        target: slackClient
        function onSearchResultsReady(query, page, pages, teamId) {
            if (teamId !== navigationState.teamId) return
            searchResultsDialog.resultTeamId = teamId
            listView.model = slackClient.getSearchMessages(teamId)
            searchResultsDialog.searchQuery = query
            searchResultsDialog.currentPage = page
            searchResultsDialog.totalPages = pages
            searchResultsDialog.open()
            busy.visible = false
        }
        function onChannelOpenRequested(teamId, channel) {
            if (teamId === searchResultsDialog.resultTeamId)
                searchResultsDialog.close()
        }
        function onSearchStarted() {
            busy.visible = true
        }
    }

    Connections {
        target: navigationState
        function onTeamChanged() {
            searchResultsDialog.close()
            listView.model = null
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.paddingSmall
        spacing: Theme.paddingMedium
        Label {
            Layout.fillWidth: true
            font.bold: true
            font.pixelSize: Theme.fontSizeHuge
            text: qsTr("Search results for: ") + searchQuery
        }

        ListView {
            id: listView
            Layout.fillWidth: true
            Layout.fillHeight: true
            ScrollBar.vertical: ModernScrollBar {}
            verticalLayoutDirection: ListView.BottomToTop
            clip: true
            spacing: Theme.paddingMedium
            delegate: MessageListItem {
                width: listView.width - listView.ScrollBar.vertical.width
                isSearchResult: true
                messageWorkspaceId: searchResultsDialog.resultTeamId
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
