import QtQuick
import QtQuick.Controls.Basic

// The phone's frame for the same dialogs: inside the screen, over a dimmed app. Back closes it unless closePolicy says otherwise.
Popup {
    id: root

    readonly property real maxWidth: (parent ? parent.width : Theme.windowWidth) - 2 * Theme.dialogMargin
    readonly property real maxHeight: (parent ? parent.height : Theme.windowHeight) - 2 * Theme.dialogMargin

    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    focus: true
    padding: Theme.dialogPadding
    closePolicy: Popup.CloseOnEscape
    height: contentItem.childrenRect.height + 2 * padding

    contentItem: Item {}
    background: Rectangle {
        color: Theme.dialogBg
        border.color: Theme.menuBorder
        radius: Theme.dialogRadius
    }
    Overlay.modal: Rectangle { color: Theme.scrim }
}
