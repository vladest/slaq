import QtQuick
import QtQuick.Controls
import QtQuick.Window
import ".."
import "../components"

PanelDrawer {
    id: connectionPanel
    width: parent.width
    height: content.height + Theme.paddingLarge
    property bool reconnecting: false

    edge: Qt.TopEdge

    Row {
        id: content
        width: parent.width - Theme.paddingLarge * (Screen.devicePixelRatio >= 90 ? 4 : 2)
        anchors.centerIn: parent
        spacing: Theme.paddingMedium

        Label {
            id: statusMessage
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Disconnected")
        }

        BusyIndicator {
            id: busyIndicator
            running: connectionPanel.opened && connectionPanel.reconnecting
            visible: running
            anchors.verticalCenter: parent.verticalCenter
        }

        Button {
            id: reconnectButton
            text: qsTr("Reconnect")
            anchors.verticalCenter: parent.verticalCenter
            enabled: !slackClient.isOnline
            onClicked: {
                slackClient.reconnectClient()
            }
        }
    }

    Connections {
        target: slackClient
        function onConnected(teamId) {
            statusMessage.text = qsTr("Connected")
            connectionPanel.reconnecting = false
            connectionPanel.close()
            reconnectButton.enabled = false
        }

        function onReconnecting(teamId) {
            statusMessage.text = qsTr("Reconnecting")
            connectionPanel.reconnecting = true
            connectionPanel.open()
            reconnectButton.enabled = false
        }

        function onDisconnected(teamId) {
            statusMessage.text = qsTr("Disconnected")
            connectionPanel.reconnecting = false
            connectionPanel.open()
            reconnectButton.enabled = true
        }

        function onNetworkOff(teamId) {
            statusMessage.text = qsTr("No network connection")
            connectionPanel.reconnecting = false
            connectionPanel.open()
            reconnectButton.enabled = false
        }
    }
}
