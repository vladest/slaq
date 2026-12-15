import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: linkPopup

    property string initialText: ""
    property string initialUrl: ""
    signal linkAccepted(string url, string label)
    signal restoreFocus()

    width: 340
    padding: 12
    modal: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside | Popup.CloseMultiple

    onAboutToShow: {
        errorLabel.visible = false
        textField.text = initialText
        urlField.text = initialUrl
        if (initialText.length > 0) {
            urlField.forceActiveFocus()
            urlField.selectAll()
        } else {
            textField.forceActiveFocus()
        }
    }

    function submit() {
        const rawUrl = urlField.text.trim()
        if (rawUrl.length === 0) {
            errorLabel.text = qsTr("Please enter a valid URL (https://...)")
            errorLabel.visible = true
            urlField.forceActiveFocus()
            return
        }
        linkAccepted(rawUrl, textField.text.trim())
        linkPopup.close()
        linkPopup.restoreFocus()
    }

    background: Rectangle {
        radius: 8
        color: linkPopup.palette.window
        border.width: 1
        border.color: Qt.rgba(linkPopup.palette.windowText.r, linkPopup.palette.windowText.g, linkPopup.palette.windowText.b, 0.22)
    }

    contentItem: ColumnLayout {
        spacing: 8

        Label {
            text: qsTr("Add link")
            font.pixelSize: 14
            font.bold: true
        }

        Label {
            text: qsTr("Text")
            font.pixelSize: 11
            opacity: 0.7
        }

        TextField {
            id: textField
            Layout.fillWidth: true
            placeholderText: qsTr("Display text (optional)")
            selectByMouse: true
            onAccepted: urlField.forceActiveFocus()
        }

        Label {
            text: qsTr("Link")
            font.pixelSize: 11
            opacity: 0.7
        }

        TextField {
            id: urlField
            Layout.fillWidth: true
            placeholderText: qsTr("https://example.com")
            selectByMouse: true
            onAccepted: linkPopup.submit()
        }

        Label {
            id: errorLabel
            visible: false
            color: "#e01e5a"
            font.pixelSize: 11
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }

        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            Button {
                text: qsTr("Cancel")
                flat: true
                onClicked: {
                    linkPopup.close()
                    linkPopup.restoreFocus()
                }
            }
            Button {
                text: qsTr("Save")
                highlighted: true
                enabled: urlField.text.trim().length > 0
                onClicked: linkPopup.submit()
            }
        }
    }
}
