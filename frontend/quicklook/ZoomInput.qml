import QtQuick

// Lies over a picture or a PDF and zooms it with two fingers, a double tap or the wheel. The view under it takes its
// size and scale from here; dragging and scrolling stay the view's own.
Item {
    id: root

    required property Flickable view
    property size content                                    // as large as it is shown in the full view
    property alias endless: zoom.endless
    property bool plainWheel: false                          // the wheel zooms without Ctrl too
    readonly property alias level: zoom.level
    readonly property alias zoomed: zoom.zoomed
    readonly property alias extent: zoom.extent
    readonly property alias pinching: pinch.active

    function step(steps) { show(zoom.step(steps, Qt.point(width / 2, height / 2), offset())) }
    function reset() {
        if (!zoomed) return
        show(zoom.reset(Qt.point(width / 2, height / 2), offset()))
    }
    function part(page, area, scale) { return zoom.part(page, area, scale) }
    function sharpSize(original, shown, vector) { return zoom.sharpSize(original, shown, vector) }

    function offset() { return Qt.point(view.contentX, view.contentY) }
    function show(place) {
        view.cancelFlick()
        view.contentX = place.x
        view.contentY = place.y
        view.returnToBounds()
    }

    ZoomModel {
        id: zoom
        view: Qt.size(root.width, root.height)
        content: root.content
    }
    PinchHandler {
        id: pinch
        target: null
        grabPermissions: PointerHandler.CanTakeOverFromAnything
        onScaleChanged: (delta) => root.show(zoom.by(delta, centroid.position, root.offset()))
        onTranslationChanged: (delta) => {
            const now = root.offset()
            root.show(zoom.by(1, centroid.position, Qt.point(now.x - delta.x / zoom.level, now.y - delta.y / zoom.level)))
        }
    }
    TapHandler {
        enabled: Theme.phone
        onDoubleTapped: (point) => root.show(zoom.toggle(point.position, root.offset()))
    }
    WheelHandler {
        enabled: !Theme.phone
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        acceptedModifiers: root.plainWheel ? Qt.KeyboardModifierMask : Qt.ControlModifier
        target: null
        onWheel: (event) => root.show(zoom.step(event.angleDelta.y / 120, point.position, root.offset()))
    }
}
