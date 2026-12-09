import QtQuick

Canvas {
    required property string symbol
    required property color stroke
    implicitWidth: 16
    implicitHeight: 16
    onSymbolChanged: requestPaint()
    onStrokeChanged: requestPaint()
    onPaint: {
        const p = getContext("2d")
        p.reset()
        p.scale(width / 20, height / 20)
        p.strokeStyle = stroke
        p.lineWidth = 1.7
        p.lineCap = "round"
        p.lineJoin = "round"
        p.beginPath()
        if (symbol === "lock") {
            p.rect(4, 9, 12, 9)
            p.moveTo(6.5, 9); p.lineTo(6.5, 6)
            p.arc(10, 6, 3.5, Math.PI, 0)
            p.lineTo(13.5, 9)
        } else if (symbol === "hash") {
            p.moveTo(8, 3); p.lineTo(6, 17)
            p.moveTo(14, 3); p.lineTo(12, 17)
            p.moveTo(4, 8); p.lineTo(17, 8)
            p.moveTo(3, 13); p.lineTo(16, 13)
        } else if (symbol === "headphones") {
            p.arc(10, 10, 7, Math.PI, 2 * Math.PI)
            p.rect(3, 10, 3, 6); p.rect(14, 10, 3, 6)
        } else if (symbol === "folder") {
            p.moveTo(2, 5); p.lineTo(8, 5); p.lineTo(10, 7)
            p.lineTo(18, 7); p.lineTo(18, 16); p.lineTo(2, 16); p.closePath()
        } else if (symbol === "search") {
            p.arc(8.5, 8.5, 5.5, 0, Math.PI * 2)
            p.moveTo(12.5, 12.5); p.lineTo(17, 17)
        } else if (symbol === "members") {
            p.arc(10, 6, 3, 0, Math.PI * 2)
            p.moveTo(3, 17); p.bezierCurveTo(3, 9, 17, 9, 17, 17)
        } else if (symbol === "info") {
            p.arc(10, 10, 8, 0, Math.PI * 2)
            p.moveTo(10, 9); p.lineTo(10, 14)
            p.moveTo(10, 6); p.lineTo(10, 6.3)
        }
        p.stroke()
    }
}
