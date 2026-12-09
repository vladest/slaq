import QtQuick
import QtQuick.Controls
import SlaqQmlModels 1.0
import ".."

Grid {
    id: grid
    columns: 10
    rows: Math.ceil(rep.count / columns)
    spacing: 0
    property alias model: rep.model
    readonly property int count: rep.count

    signal emojiHovered(string shortName, string name)
    signal emojiActivated(var einfo)

    Repeater {
        id: rep
        delegate: Rectangle {
            id: itemRect
            readonly property var einfo: model.modelData !== undefined ? model.modelData : rep.model.get(index)
            readonly property bool isCustom: einfo != null && (einfo.imagesExist & EmojiInfo.ImageSlackTeam) !== 0
            readonly property string primaryShortName: (einfo != null && einfo.shortNames && einfo.shortNames.length > 0)
                                                       ? einfo.shortNames[0] : ""
            width: Theme.headerSize
            height: Theme.headerSize
            color: mouseArea.containsMouse ? palette.midlight : "transparent"
            radius: 4

            Image {
                anchors.fill: parent
                anchors.margins: 3
                visible: itemRect.isCustom
                asynchronous: true
                smooth: true
                cache: true
                sourceSize: Qt.size(Theme.headerSize, Theme.headerSize)
                fillMode: Image.PreserveAspectFit
                source: itemRect.isCustom && itemRect.primaryShortName.length > 0
                        ? "image://emoji/" + itemRect.primaryShortName : ""
            }

            Label {
                visible: !itemRect.isCustom
                anchors.fill: parent
                text: itemRect.einfo != null ? itemRect.einfo.unified : ""
                font.family: imagesCache.emojiFontFamily
                font.pixelSize: Theme.headerSize - 6
                renderType: Text.QtRendering
                verticalAlignment: Text.AlignVCenter
                horizontalAlignment: Text.AlignHCenter
            }

            MouseArea {
                id: mouseArea
                anchors.fill: parent
                hoverEnabled: true
                onEntered: {
                    grid.emojiHovered(itemRect.primaryShortName,
                                      itemRect.einfo != null ? itemRect.einfo.name : "")
                }
                onExited: {
                    grid.emojiHovered("", "")
                }
                onClicked: {
                    grid.emojiActivated(itemRect.einfo)
                }
            }
        }
    }
}
