import QtQuick
import QtQuick.Controls.Basic

// The places, sliding in from the left.
Drawer {
    id: root

    property var session
    signal settingsRequested()
    signal connectRequested()
    signal placeMenuRequested(var place, real sceneX, real sceneY)

    function go(place) {
        close()
        if (place.path !== "") session.navigate(place.path)
        else if (place.kind === "network") PlacesController.connectSavedShare(place.address)
    }

    component Header: Text {
        leftPadding: Theme.phonePadding + Theme.phoneRowMargin
        height: Theme.phoneButtonHeight
        verticalAlignment: Text.AlignVCenter
        font.pixelSize: Theme.phoneSmallFontSize
        color: Theme.textDim
    }
    component PlaceRow: PhoneSidebarRow {
        required property var modelData
        name: modelData.name
        icon: modelData.iconKey ? Icons.forFolder(modelData.iconKey) : Icons.forPlace(modelData.kind)
        iconColor: modelData.iconKey || modelData.colorKey ? Theme.folderColor(modelData.colorKey) : active ? Theme.accent : Theme.textMuted
        active: modelData.path !== "" && root.session?.path === modelData.path
        dimmed: modelData.path === ""
        onClicked: root.go(modelData)
        onHeld: (sceneX, sceneY) => root.placeMenuRequested(modelData, sceneX, sceneY)
    }

    width: Math.min(Theme.phoneSidebarWidth, parent ? parent.width : 0)
    height: parent ? parent.height : 0
    edge: Qt.LeftEdge
    focus: true                         // so Back closes it
    background: Rectangle {
        color: Theme.sidebarBg
        topRightRadius: Theme.dialogRadius
        bottomRightRadius: Theme.dialogRadius
    }
    Overlay.modal: Rectangle { color: Theme.scrim }

    contentItem: Flickable {
        contentHeight: column.height + column.y
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: column
            y: root.parent ? root.parent.SafeArea.margins.top + Theme.toolbarMargin : 0
            width: parent.width

            Repeater { model: PlacesController.places; delegate: PlaceRow {} }
            Header { visible: PlacesController.bookmarks.length > 0; text: "Pinned" }
            Repeater { model: PlacesController.bookmarks; delegate: PlaceRow {} }
            Header { visible: PlacesController.drives.length > 0; text: "Drives" }
            Repeater { model: PlacesController.drives; delegate: PlaceRow {} }
            Header { text: "Network" }
            Repeater { model: PlacesController.shares; delegate: PlaceRow {} }
            PhoneSidebarRow {
                name: "Connect to Server…"
                icon: Icons.network
                onClicked: { root.close(); root.connectRequested() }
            }
            Header { text: "" }
            PhoneSidebarRow {
                name: "Settings"
                icon: Icons.settings
                dot: UpdateController.available
                onClicked: { root.close(); root.settingsRequested() }
            }
        }
    }
}
