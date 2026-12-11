import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import com.iskrembilen 1.0

import ".."
import "../components"

Drawer {
    dim: false
    id: chatSelect

    property alias searchInput: searchInput
    y: Theme.paddingMedium
    bottomMargin: Theme.paddingMedium

    closePolicy: Popup.CloseOnEscape | Popup.CloseOnReleaseOutside
    edge: Qt.RightEdge
    width: 0.3 * window.width
    height: window.height - Theme.paddingMedium
    property string state: "none"

    onClosed: state = "none"

    Component {
        id: channelsListComponent
        ChannelsSelectView {}
    }

    Component {
        id: usersListComponent
        UsersSelectView {}
    }

    ColumnLayout {
        anchors.fill: parent
        TextField {
            id: searchInput
            Layout.fillWidth: true
            Layout.margins: 5
            placeholderText: qsTr("Search...")
        }
        Loader {
            id: loader
            Layout.fillHeight: true
            Layout.fillWidth: true
            sourceComponent: {
                if (chatSelect.state === "none")
                    return undefined;
                else if (chatSelect.state === "channels")
                    return channelsListComponent;
                else if (chatSelect.state === "users")
                    return usersListComponent;
            }
        }
    }
}
