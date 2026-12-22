import QtQuick

WheelHandler {
    required property Flickable view
    target: null
    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad

    onWheel: event => {
        // Keep mouse wheel steps independent of touchpad sensitivity.
        // Use the history row height so long messages don't cause huge jumps.
        const delta = event.pixelDelta.y * 2.0 || event.angleDelta.y / 120 * view.Window.window.scaled(44) * 3
        if (!delta || view.contentHeight <= view.height) {
            event.accepted = false
            return
        }
        event.accepted = true
        view.cancelFlick()
        const bottom = view.originY + view.contentHeight - view.height
        view.contentY = Math.max(view.originY, Math.min(bottom, view.contentY - delta))
    }
}
