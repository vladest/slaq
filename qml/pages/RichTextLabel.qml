import QtQuick
import ".."
import QtQuick.Controls

Label {
    property string value: ""

    wrapMode: Text.Wrap
    textFormat: Text.RichText
    text: value.length > 0 ? "<style>a:link { color: " + Theme.highlightColor + "; }</style>" + value : ""
}
