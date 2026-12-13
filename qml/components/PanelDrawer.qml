import QtQuick.Controls

Drawer {
    parent: Overlay.overlay
    modal: true
    dim: false
    closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
}
