pragma Singleton

import QtQuick

QtObject {
    function dark(p) { return p.window.hslLightness < 0.5 }
    function primary(p) { return dark(p) ? "#ffffff" : p.windowText }
    function muted(p) { return dark(p) ? "#9a9b9e" : "#595c61" }
    function secondary(p) { return dark(p) ? "#8e9095" : "#62656b" }
    function divider(p) { return dark(p) ? "#2c2d30" : "#d6d7da" }
    function selected(p) { return dark(p) ? "#2b2e35" : "#e4e8ed" }

    readonly property int paddingLarge: 20
    readonly property int paddingMedium: 10
    readonly property int paddingSmall: 5
    readonly property int paddingTiny: 2

    readonly property int avatarSize: 64

    readonly property int headerSize: 32
    readonly property int itemSize: 40

    readonly property int fontSizeHuge: 20
    readonly property int fontSizeLarge: 17
    readonly property int fontSizeMedium: 12
    readonly property int fontSizeSmall: 10
    readonly property int fontSizeTiny: 8
}
