import QtQuick

// The folder's name with its buttons, or how many items are selected.
Rectangle {
    id: root

    property var session
    property bool selecting: false
    signal placesClicked()
    signal searchClicked()
    signal menuRequested(real sceneX, real sceneY)
    signal selectionEnded()

    height: Theme.phoneBarHeight
    color: selecting ? Theme.selectionBg : Theme.toolbarBg

    PhoneButton {
        id: places
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        icon: root.selecting ? Icons.close : Icons.bars
        dot: !root.selecting && UpdateController.available
        onClicked: root.selecting ? root.selectionEnded() : root.placesClicked()
    }
    Column {
        anchors.left: places.right
        anchors.right: buttons.left
        anchors.verticalCenter: parent.verticalCenter
        Text {
            width: parent.width
            text: root.selecting ? root.session.selectionText : root.session.title
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
            font.pixelSize: root.selecting ? Theme.phoneFontSize : Theme.phoneTitleSize
            font.weight: Font.DemiBold
            color: Theme.text
        }
        Text {
            width: parent.width
            visible: !root.selecting
            text: root.session.changingFolder ? " " : [root.session.itemsText, root.session.diskText].filter((part) => part).join("   ·   ")
            elide: Text.ElideRight
            font.pixelSize: Theme.phoneSmallFontSize
            color: Theme.textMuted
        }
    }
    Row {
        id: buttons
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        PhoneButton {
            visible: !root.selecting && root.session.canGoUp
            icon: Icons.up
            onClicked: root.session.goUp()
        }
        PhoneButton {
            visible: !root.selecting && root.session.canWrite
            icon: Icons.search
            onClicked: root.searchClicked()
        }
        PhoneButton {
            icon: Icons.moreVertical
            onClicked: {
                const place = mapToItem(null, width, height)
                root.menuRequested(place.x, place.y)
            }
        }
    }
}
