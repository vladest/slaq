import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ".."
import "../pages"
import "../components"

Drawer {
    id: searchResultsDialog

    y: Theme.paddingMedium
    bottomMargin: Theme.paddingMedium

    edge: Qt.RightEdge
    width: 0.6 * window.width
    height: window.height - Theme.paddingMedium
    property string searchQuery: ""
    property int currentPage: -1
    property int totalPages: -1

    Connections {
        target: SlackClient
        function onSearchResultsReady(query, page, pages) {
            if (listView.model == null) {
                listView.model = SlackClient.getSearchMessages(teamsSwipe.currentItem.item.teamId)
            }
            searchResultsDialog.searchQuery = query
            searchResultsDialog.currentPage = page
            searchResultsDialog.totalPages = pages
            searchResultsDialog.open()
            busy.visible = false
        }
        function onSearchStarted() {
            busy.visible = true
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
