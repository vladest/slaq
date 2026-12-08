import QtQuick
import QtQuick.Controls

ScrollBar {
    id: control

    property real wheelStepPixels: 150
    property bool enableSmoothWheel: true

    policy: ScrollBar.AsNeeded
    minimumSize: 0.08
    hoverEnabled: true
    padding: 2

    implicitWidth: orientation === Qt.Vertical
                   ? 12
                   : Math.max(implicitBackgroundWidth + leftInset + rightInset,
                              implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: orientation === Qt.Horizontal
                    ? 12
                    : Math.max(implicitBackgroundHeight + topInset + bottomInset,
                               implicitContentHeight + topPadding + bottomPadding)

    readonly property bool scrollVisible: size < 1.0 && size > 0.0
    readonly property bool expanded: hovered || pressed
    property var _targetFlickable: null
    property var _wheelScroller: null
    property real _pendingDelta: 0
    readonly property bool wheelScrolling: smoothScrollAnim.running

    function _clampY(y) {
        if (!_targetFlickable) {
            return y
        }
        const minY = _targetFlickable.originY
        const maxY = minY + Math.max(0, _targetFlickable.contentHeight - _targetFlickable.height)
        return Math.max(minY, Math.min(maxY, y))
    }

    background: Rectangle {
        visible: control.scrollVisible
        implicitWidth: control.orientation === Qt.Vertical ? 10 : 0
        implicitHeight: control.orientation === Qt.Horizontal ? 10 : 0
        radius: Math.min(width, height) / 2
        color: control.palette.windowText
        opacity: control.expanded ? 0.08 : 0.0
        Behavior on opacity {
            NumberAnimation { duration: 140; easing.type: Easing.OutCubic }
        }
    }

    contentItem: Item {
        implicitWidth: control.orientation === Qt.Vertical ? 8 : 32
        implicitHeight: control.orientation === Qt.Horizontal ? 8 : 32

        Rectangle {
            id: handlePill
            visible: control.scrollVisible
            anchors.centerIn: parent
            width: control.orientation === Qt.Vertical
                   ? (control.expanded ? 8 : 5)
                   : parent.width
            height: control.orientation === Qt.Horizontal
                    ? (control.expanded ? 8 : 5)
                    : parent.height
            radius: Math.min(width, height) / 2
            color: control.palette.windowText
            opacity: control.pressed ? 0.72
                   : control.hovered ? 0.52
                   : (control.active || control.wheelScrolling) ? 0.38
                   : 0.24

            Behavior on width {
                NumberAnimation { duration: 120; easing.type: Easing.OutCubic }
            }
            Behavior on height {
                NumberAnimation { duration: 120; easing.type: Easing.OutCubic }
            }
            Behavior on opacity {
                NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
            }
        }
    }

    FrameAnimation {
        id: smoothScrollAnim
        running: false
        onTriggered: {
            if (!control._targetFlickable || control._targetFlickable.dragging) {
                control._pendingDelta = 0
                running = false
                return
            }
            const rem = control._pendingDelta
            if (Math.abs(rem) < 0.5) {
                if (Math.abs(rem) > 0.01) {
                    control._targetFlickable.contentY = control._clampY(control._targetFlickable.contentY - rem)
                }
                control._pendingDelta = 0
                running = false
                return
            }
            const factor = Math.min(1.0, Math.max(0.18, frameTime * 22.0))
            const step = rem * factor
            const prevY = control._targetFlickable.contentY
            const nextY = control._clampY(prevY - step)
            control._targetFlickable.contentY = nextY
            if (Math.abs(nextY - prevY) < 0.05) {
                control._pendingDelta = 0
                running = false
            } else {
                control._pendingDelta = rem - step
            }
        }
    }

    Component {
        id: wheelScrollerComponent
        WheelHandler {
            orientation: Qt.Vertical
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            target: null

            onWheel: function(event) {
                const flickable = control._targetFlickable
                if (!flickable || flickable.contentHeight <= flickable.height) {
                    event.accepted = false
                    return
                }
                if (event.pixelDelta && event.pixelDelta.y !== 0) {
                    control._pendingDelta = 0
                    smoothScrollAnim.running = false
                    flickable.cancelFlick()
                    flickable.contentY = control._clampY(flickable.contentY - event.pixelDelta.y * 1.4)
                    event.accepted = true
                    return
                }
                if (event.angleDelta && event.angleDelta.y !== 0) {
                    const delta = (event.angleDelta.y / 120.0) * control.wheelStepPixels
                    if ((control._pendingDelta > 0 && delta < 0) || (control._pendingDelta < 0 && delta > 0)) {
                        control._pendingDelta = delta
                    } else {
                        control._pendingDelta += delta
                    }
                    flickable.cancelFlick()
                    smoothScrollAnim.running = true
                    event.accepted = true
                    return
                }
                event.accepted = false
            }
        }
    }

    Component.onCompleted: {
        if (enableSmoothWheel && orientation === Qt.Vertical && parent) {
            const p = parent
            let targetFlickable = null
            if (p.contentY !== undefined) {
                targetFlickable = p
            } else if (p.contentItem && p.contentItem.contentY !== undefined) {
                targetFlickable = p.contentItem
            }
            if (targetFlickable) {
                _targetFlickable = targetFlickable
                if (targetFlickable.boundsBehavior !== undefined) {
                    targetFlickable.boundsBehavior = Flickable.StopAtBounds
                }
                _wheelScroller = wheelScrollerComponent.createObject(targetFlickable)
            }
        }
    }

    Component.onDestruction: {
        smoothScrollAnim.running = false
        if (_wheelScroller) {
            _wheelScroller.destroy()
            _wheelScroller = null
        }
        _targetFlickable = null
    }
}
