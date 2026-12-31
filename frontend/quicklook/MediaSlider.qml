import QtQuick
import QtQuick.Controls.Basic

// The seek and volume bars in quick look.
Slider {
    id: root

    focusPolicy: Qt.NoFocus                         // the keys belong to quick look
    implicitHeight: Theme.quickLookControlsHeight
    padding: 0
    background: Rectangle {
        y: (root.height - height) / 2
        width: root.width
        height: Theme.quickLookTrackHeight
        radius: height / 2
        color: Theme.quickLookHoverBg
        Rectangle {
            width: root.handle.x + root.handle.width / 2
            height: parent.height
            radius: height / 2
            color: Theme.quickLookText
        }
    }
    handle: Rectangle {
        x: root.visualPosition * (root.width - width)
        y: (root.height - height) / 2
        width: Theme.quickLookKnobSize
        height: width
        radius: width / 2
        color: Theme.quickLookText
    }
}
