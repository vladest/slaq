import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ".."
import "../components"

Popup {
    id: connectionPanel

    parent: Overlay.overlay
    x: Math.round((window.width - width) / 2)
    y: Theme.paddingMedium
    width: Math.min(460, Math.max(280, window.width - Theme.paddingLarge * 2))
    padding: 10
    modal: false
    dim: false
    focus: false
    closePolicy: Popup.NoAutoClose

    property bool reconnecting: false
    property bool networkDown: false
    property string activeTeamId: ""

    background: Rectangle {
        radius: 10
        color: Theme.dark(connectionPanel.palette) ? "#2b2528" : "#fff5f5"
        border.width: 1
        border.color: connectionPanel.reconnecting
                      ? (Theme.dark(connectionPanel.palette) ? "#5a4d2b" : "#e5c07b")
                      : "#e01e5a"
    }

    contentItem: RowLayout {
        spacing: Theme.paddingMedium

        BusyIndicator {
            id: busyIndicator
            Layout.preferredWidth: 20
            Layout.preferredHeight: 20
            running: connectionPanel.opened && connectionPanel.reconnecting
            visible: running
        }

        Label {
            id: statusMessage
            Layout.fillWidth: true
            elide: Text.ElideRight
            font.pixelSize: 13
            font.weight: Font.Medium
            color: Theme.primary(connectionPanel.palette)
            text: qsTr("Disconnected")
        }

        Button {
            id: reconnectButton
            text: qsTr("Reconnect")
            implicitHeight: 28
            visible: !connectionPanel.networkDown
            onClicked: {
                connectionPanel.reconnecting = true
                statusMessage.text = qsTr("Reconnecting…")
                slackClient.reconnectClient()
            }
        }

        ToolButton {
            text: "✕"
            font.pixelSize: 14
            implicitWidth: 26
            implicitHeight: 26
            padding: 0
            focusPolicy: Qt.NoFocus
            Accessible.name: qsTr("Dismiss")
            onClicked: connectionPanel.close()
        }
    }

    Connections {
        target: slackClient
        function onConnected(teamId) {
            if (teamId !== navigationState.teamId && teamId !== connectionPanel.activeTeamId) {
                return
            }
            connectionPanel.reconnecting = false
            connectionPanel.networkDown = false
            connectionPanel.activeTeamId = ""
            connectionPanel.close()
        }

        function onReconnecting(teamId) {
            if (navigationState.teamId.length > 0 && teamId !== navigationState.teamId) {
                return
            }
            connectionPanel.activeTeamId = teamId
            connectionPanel.networkDown = false
            connectionPanel.reconnecting = true
            statusMessage.text = qsTr("Connection lost — reconnecting…")
            connectionPanel.open()
        }

        function onDisconnected(teamId) {
            if (navigationState.teamId.length > 0 && teamId !== navigationState.teamId) {
                return
            }
            connectionPanel.activeTeamId = teamId
            connectionPanel.networkDown = false
            connectionPanel.reconnecting = false
            statusMessage.text = qsTr("Disconnected from Slack")
            connectionPanel.open()
        }

        function onNetworkOff(teamId) {
            if (navigationState.teamId.length > 0 && teamId !== navigationState.teamId) {
                return
            }
            connectionPanel.activeTeamId = teamId
            connectionPanel.networkDown = true
            connectionPanel.reconnecting = false
            statusMessage.text = qsTr("No network connection")
            connectionPanel.open()
        }
    }
}
