import QtQuick

// The blue line above a list or a preview. It fills up while a file is downloaded; when nobody knows how far something is,
// a piece of it runs along, but only if it takes longer than a moment.
Item {
    id: root

    property real progress: -1               // 0 to 1, or below 0 if there is nothing to download
    property bool loading: false
    readonly property bool filling: progress >= 0

    height: Theme.loadingLineHeight
    clip: true
    visible: filling || (loading && !delay.running)

    onLoadingChanged: if (loading) delay.restart()
    Timer {
        id: delay
        interval: Theme.loadingDelayMs
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.accent
        opacity: Theme.loadingLineTrack
    }
    Rectangle {
        id: bar
        property real run: 0
        x: root.filling ? 0 : run * (root.width - width)
        width: root.width * (root.filling ? Math.min(1, root.progress) : Theme.loadingLinePiece)
        height: parent.height
        color: Theme.accent

        SequentialAnimation on run {
            running: root.visible && !root.filling
            loops: Animation.Infinite
            NumberAnimation { from: 0; to: 1; duration: Theme.loadingLineRunMs; easing.type: Easing.InOutQuad }
            NumberAnimation { from: 1; to: 0; duration: Theme.loadingLineRunMs; easing.type: Easing.InOutQuad }
        }
    }
}
