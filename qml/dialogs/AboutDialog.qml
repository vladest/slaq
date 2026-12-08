import QtQuick
import QtQuick.Window
import QtQuick.Controls
import "../pages"
import "../components"
import ".."

LazyLoadDialog {
    sourceComponent: Dialog {
        id: aboutDialog
        x: Math.round((window.width - width) / 2)
        y: Math.round(window.height / 6)
        width: Math.round(Math.min(window.width, window.height) / 3 * 2)
        height: Math.round(Math.min(window.width, window.height) / 3 * 2)
        modal: true
        focus: true

        standardButtons: Dialog.Ok

        title: qsTr("About")

        Flickable {
            anchors.fill: parent
            clip: true
            ScrollBar.vertical: ModernScrollBar {}

            contentWidth: column.width
            contentHeight: column.height

            Column {
                id: column

                width: aboutDialog.width
                spacing: Theme.paddingLarge

                Label {
                    x: aboutDialog.padding
                    text: "Slaq " + SlackClient.version
                    font.pointSize: Theme.fontSizeHuge
                }

                Label {
                    x: aboutDialog.padding
                    text: "built at " + SlackClient.buildTime
                    font.pointSize: Theme.fontSizeSmall
                }

                Label {
                    x: aboutDialog.padding
                    width: parent.width - Theme.paddingLarge * 2
                    wrapMode: Text.Wrap
                    text: qsTr("Unoffical Slack client which doesn't eat all your RAM")
                    font.pointSize: Theme.fontSizeSmall
                }

                Label {
                    x: aboutDialog.padding
                    width: parent.width - Theme.paddingLarge * 2
                    wrapMode: Text.Wrap
                    font.pointSize: Theme.fontSizeSmall
                    text: qsTr("Browse channel and post new messages. Channels are updated real-time when new messages are posted.")
                }

                Label {
                    x: aboutDialog.padding
                    width: parent.width - Theme.paddingLarge * 2
                    font.pointSize: Theme.fontSizeSmall
                    text: qsTr("Source code and issues in <a href='%1'>Github</a>.").arg("https://github.com/sandsmark/slaq")
                    onLinkActivated: function(link) { SlackClient.openExternalUrl(link) }
                }
            }
        }
    }
}
