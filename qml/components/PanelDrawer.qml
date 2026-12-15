import QtQuick
import QtQuick.Controls

Drawer {
    parent: Overlay.overlay
    modal: true
    dim: true
    closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape

    // Qt sizes a drawer's dimmer to its span. Include the margins above and
    // below a partial-height panel in the modal hit area as well.
    Overlay.modal: Item {
        containmentMask: QtObject {
            function contains(point: point): bool { return true }
        }
    }
}
