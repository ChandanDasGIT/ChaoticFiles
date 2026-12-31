import QtQuick

// The search field with the buttons in it, or how many items are selected, the tabs if there are several, and the
// folder's name.
Item {
    id: root

    property var session
    property bool selecting: false
    signal placesClicked()
    signal searchClicked()
    signal menuRequested(real sceneX, real sceneY)
    signal selectionEnded()
    signal tabLeaving()

    height: Theme.phoneTopHeight + (tabs.visible ? tabs.height + Theme.toolbarMargin : 0)

    Rectangle {
        id: field
        x: Theme.phonePadding
        y: Theme.toolbarMargin
        width: parent.width - 2 * Theme.phonePadding
        height: Theme.phoneButtonHeight
        radius: height / 2
        color: root.selecting ? Theme.selectionBg : Theme.fieldBg

        MouseArea {
            anchors.fill: parent
            enabled: !root.selecting && root.session.canWrite
            onClicked: root.searchClicked()
        }
        PhoneButton {
            id: places
            icon: root.selecting ? Icons.close : Icons.bars
            dot: !root.selecting && UpdateController.available
            onClicked: root.selecting ? root.selectionEnded() : root.placesClicked()
        }
        Text {
            anchors.left: places.right
            anchors.right: more.left
            anchors.verticalCenter: parent.verticalCenter
            text: root.selecting ? root.session.selectionText : root.session.canWrite ? "Search files" : "ChaoticFiles"
            elide: Text.ElideRight
            font.pixelSize: Theme.phoneFontSize
            color: root.selecting ? Theme.text : Theme.textMuted
        }
        PhoneButton {
            id: more
            anchors.right: parent.right
            icon: Icons.moreVertical
            onClicked: {
                const place = mapToItem(null, width, height)
                root.menuRequested(place.x, place.y)
            }
        }
    }
    PhoneTabs {
        id: tabs
        x: Theme.phonePadding
        width: parent.width - 2 * Theme.phonePadding
        anchors.top: field.bottom
        anchors.topMargin: Theme.toolbarMargin
        visible: count > 1
        onLeaving: root.tabLeaving()
    }
    Item {
        id: below
        anchors.top: tabs.visible ? tabs.bottom : field.bottom
    }
    Column {
        anchors.left: parent.left
        anchors.leftMargin: Theme.phonePadding + 4
        anchors.right: view.left
        anchors.top: below.bottom
        anchors.topMargin: Theme.toolbarMargin
        Text {
            width: parent.width
            text: root.session.title
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
            font.pixelSize: Theme.phoneHeadingSize
            color: Theme.text
        }
        Text {
            width: parent.width
            text: root.session.changingFolder ? " " : [root.session.itemsText, root.session.diskText].filter((part) => part).join("   ·   ")
            elide: Text.ElideRight
            font.pixelSize: Theme.phoneSmallFontSize
            color: Theme.textMuted
        }
    }
    PhoneButton {
        id: view
        anchors.right: up.visible ? up.left : parent.right
        anchors.rightMargin: up.visible ? 0 : Theme.phonePadding
        anchors.top: below.bottom
        anchors.topMargin: Theme.toolbarMargin
        icon: root.session.viewMode === 0 ? Icons.grid : Icons.list
        onClicked: root.session.toggleViewMode()
    }
    PhoneButton {
        id: up
        anchors.right: parent.right
        anchors.rightMargin: Theme.phonePadding
        anchors.top: below.bottom
        anchors.topMargin: Theme.toolbarMargin
        visible: root.session.canGoUp
        icon: Icons.up
        onClicked: root.session.goUp()
    }
}
