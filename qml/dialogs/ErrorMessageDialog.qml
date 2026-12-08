import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs as DD

DD.MessageDialog {
    id: dialog
    property int timeout: 0

    property Connections conn: Connections {
        target: SlackClient
        function onError(err) {
            showError(err.domain, err.error_str, err.details, err.timeout)
        }
    }

    buttons: DD.MessageDialog.Ok

    property Timer timer: Timer {
        interval: dialog.timeout
        onTriggered: dialog.close()
    }

    function showError(errorSource, errorText, errorDetails, errorTimeout) {
        title = errorSource
        text = errorText
        detailedText = errorDetails !== undefined ? errorDetails : ""
        timeout = errorTimeout !== undefined ? errorTimeout : 0
        open()
    }

    onVisibleChanged: {
        if (visible && timeout > 0) {
            timer.start()
        }
    }
}
