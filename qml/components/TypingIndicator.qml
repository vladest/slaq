import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ".."

Label {
    id: indicator
    Layout.fillWidth: true
    Layout.leftMargin: 16
    Layout.rightMargin: 16
    // Reserve one line so typing activity never changes the message viewport.
    Layout.minimumHeight: metrics.height
    Layout.maximumHeight: metrics.height
    Layout.preferredHeight: metrics.height
    FontMetrics { id: metrics; font: indicator.font }
    font.pixelSize: Theme.fontSizeSmall
    color: Theme.muted(palette)
    textFormat: Text.PlainText
    elide: Text.ElideRight
}
