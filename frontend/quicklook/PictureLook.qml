import QtQuick

// A picture in quick look. Small ones are shown at their own size, SVGs as large as fits, big ones are loaded at the size they are shown, and
// once more with all their pixels when zoomed in.
Item {
    id: root

    property var details: ({})
    readonly property bool animated: details.animated ?? false
    readonly property var shown: animated ? moving : still
    readonly property int status: shown.status
    readonly property alias zoom: zoom

    onDetailsChanged: zoom.reset()

    Flickable {
        id: view
        width: root.width / zoom.level
        height: root.height / zoom.level
        scale: zoom.level
        transformOrigin: Item.TopLeft
        clip: zoom.zoomed
        interactive: zoom.zoomed && !zoom.pinching
        boundsBehavior: Flickable.StopAtBounds
        contentWidth: zoom.extent.width
        contentHeight: zoom.extent.height

        Item {
            x: (view.contentWidth - width) / 2
            y: (view.contentHeight - height) / 2
            width: root.width
            height: root.height

            Image {
                id: still
                readonly property bool fits: !(root.details.vector ?? false)
                    && (Theme.phone ? (root.details.width ?? 0) > 0 && root.details.width <= width && root.details.height <= height
                                    : implicitWidth <= width && implicitHeight <= height)
                anchors.fill: parent
                visible: !root.animated
                asynchronous: true
                cache: false
                autoTransform: true
                fillMode: fits ? Image.Pad : Image.PreserveAspectFit
                sourceSize.width: root.width * Screen.devicePixelRatio
                sourceSize.height: root.height * Screen.devicePixelRatio
                source: root.animated ? "" : root.details.url ?? ""
            }
            AnimatedImage {
                id: moving
                anchors.fill: parent
                visible: root.animated
                cache: false
                fillMode: !Theme.phone && implicitWidth <= width && implicitHeight <= height ? Image.Pad : Image.PreserveAspectFit
                source: root.animated ? root.details.url : ""
            }
            Image {
                readonly property size full: zoom.zoomed && !root.animated && still.status === Image.Ready
                    ? zoom.sharpSize(Qt.size(root.details.width, root.details.height),
                                     Qt.size(still.paintedWidth * Screen.devicePixelRatio, still.paintedHeight * Screen.devicePixelRatio),
                                     root.details.vector ?? false) : Qt.size(0, 0)
                anchors.centerIn: parent
                width: still.paintedWidth
                height: still.paintedHeight
                visible: status === Image.Ready
                asynchronous: true
                cache: false
                autoTransform: true
                mipmap: true
                sourceSize: full
                source: full.width > 0 ? root.details.url : ""
            }
        }
    }
    ZoomInput {
        id: zoom
        anchors.fill: parent
        enabled: root.status === Image.Ready
        view: view
        content: Qt.size(root.shown.paintedWidth, root.shown.paintedHeight)
        plainWheel: true
    }
}
