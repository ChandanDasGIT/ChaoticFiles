import QtQuick
import QtQuick.Controls.Basic

// The phone's menu, with the same entries as the desktop's (see frontend/popupmenu/PopupMenu.qml).
Item {
    id: root

    property var entries: []
    signal closed()

    function openAt(sceneX, sceneY) {
        popup.x = sceneX
        popup.y = sceneY
        popup.open()
    }

    function close() { popup.close() }

    Popup {
        id: popup
        parent: Overlay.overlay
        width: Theme.phoneMenuWidth
        height: Math.min(list.contentHeight + 2 * padding, parent ? parent.height - 2 * margins : 0)
        margins: Theme.menuPadding
        padding: Theme.menuPadding
        modal: true
        focus: true                     // so Back closes it
        onClosed: root.closed()
        background: Rectangle {
            color: Theme.menuBg
            border.color: Theme.menuBorder
            radius: Theme.menuRadius
        }
        contentItem: ListView {
            id: list
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: root.entries
            delegate: Rectangle {
                id: row
                required property var modelData
                readonly property bool line: modelData.separator ?? false
                readonly property bool usable: (modelData.enabled ?? true) && !line && !modelData.header
                width: ListView.view.width
                height: line ? 2 * Theme.menuPadding + 1 : Theme.phoneButtonHeight
                radius: Theme.controlRadius
                color: area.pressed ? Theme.pressedBg : "transparent"

                Rectangle {
                    visible: row.line
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width
                    height: 1
                    color: Theme.divider
                }
                Text {
                    id: icon
                    anchors.left: parent.left
                    anchors.leftMargin: Theme.phonePadding
                    anchors.verticalCenter: parent.verticalCenter
                    width: row.modelData.header ? 0 : Theme.phoneIconWidth
                    text: row.modelData.icon ?? ""
                    font.family: Icons.fontFamily
                    font.pixelSize: Theme.phoneIconSize
                    color: row.usable ? Theme.textMuted : Theme.textDisabled
                }
                Text {
                    anchors.left: icon.right
                    anchors.right: check.left
                    anchors.verticalCenter: parent.verticalCenter
                    text: row.modelData.header ?? row.modelData.text ?? ""
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.pixelSize: row.modelData.header ? Theme.phoneSmallFontSize : Theme.phoneFontSize
                    color: row.modelData.header ? Theme.textDim : row.usable ? Theme.text : Theme.textDisabled
                }
                Text {
                    id: check
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.phonePadding
                    anchors.verticalCenter: parent.verticalCenter
                    text: row.modelData.checked ? Icons.checkText : ""
                    font.pixelSize: Theme.phoneFontSize
                    color: Theme.accent
                }
                MouseArea {
                    id: area
                    anchors.fill: parent
                    enabled: row.usable
                    onClicked: {
                        popup.close()
                        if (row.modelData.action) row.modelData.action()
                    }
                }
            }
        }
    }
}
