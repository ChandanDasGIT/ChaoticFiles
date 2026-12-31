import QtQuick

// The places on the left: Home and the user folders, pinned folders, then mounted drives.
Rectangle {
    id: root

    property var session
    signal placeMenuRequested(var place, real sceneX, real sceneY)

    implicitWidth: Theme.sidebarWidth
    color: Theme.sidebarBg

    Flickable {
        anchors.fill: parent
        anchors.margins: Theme.sidebarPadding
        contentHeight: column.height
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        Column {
            id: column
            width: parent.width

            Repeater {
                model: PlacesController.places
                delegate: SidebarItem {
                    required property var modelData
                    width: column.width
                    name: modelData.name
                    icon: Icons.forPlace(modelData.kind)
                    active: root.session?.path === modelData.path
                    onClicked: root.session.navigate(modelData.path)
                    onMiddleClicked: TabsController.openInBackground(modelData.path)
                    onUrlsDropped: (urls) => OperationsController.dropUrls(urls, modelData.path)
                    onMenuRequested: (sceneX, sceneY) => root.placeMenuRequested(modelData, sceneX, sceneY)
                }
            }

            SidebarPinZone {
                width: column.width
                onUrlsDropped: (urls) => PlacesController.pinUrls(urls)
            }

            Repeater {
                model: PlacesController.bookmarks
                delegate: SidebarItem {
                    required property var modelData
                    required property int index
                    width: column.width
                    pinned: true
                    path: modelData.path
                    name: modelData.name
                    // later: changing the list here would remove this row while it is still handling the drop
                    onPinDropped: (urls, after) => Qt.callLater(PlacesController.pinUrls, urls, index + (after ? 1 : 0))
                    onPinMoved: (path, after) => Qt.callLater(PlacesController.moveBookmark, path, index + (after ? 1 : 0))
                    icon: modelData.iconKey ? Icons.forFolder(modelData.iconKey) : Icons.forPlace(modelData.kind)
                    iconColor: modelData.iconKey || modelData.colorKey ? Theme.folderColor(modelData.colorKey) : Theme.textMuted
                    active: root.session?.path === modelData.path
                    onClicked: root.session.navigate(modelData.path)
                    onMiddleClicked: TabsController.openInBackground(modelData.path)
                    onUrlsDropped: (urls) => OperationsController.dropUrls(urls, modelData.path)
                    onMenuRequested: (sceneX, sceneY) => root.placeMenuRequested(modelData, sceneX, sceneY)
                }
            }

            Text {
                visible: PlacesController.drives.length > 0
                height: Theme.sidebarHeaderHeight
                leftPadding: Theme.sidebarPadding
                verticalAlignment: Text.AlignBottom
                bottomPadding: 6
                text: "Drives"
                font.pixelSize: Theme.smallFontSize
                color: Theme.textDim
            }

            Repeater {
                model: PlacesController.drives
                delegate: SidebarItem {
                    required property var modelData
                    width: column.width
                    name: modelData.name
                    icon: Icons.forPlace(modelData.kind)
                    dimmed: !modelData.mounted
                    active: modelData.mounted && root.session?.path === modelData.path
                    onClicked: {
                        if (modelData.mounted) root.session.navigate(modelData.path)
                        else PlacesController.mount(modelData.device)
                    }
                    onMiddleClicked: if (modelData.mounted) TabsController.openInBackground(modelData.path)
                    onUrlsDropped: (urls) => { if (modelData.mounted) OperationsController.dropUrls(urls, modelData.path) }
                    onMenuRequested: (sceneX, sceneY) => root.placeMenuRequested(modelData, sceneX, sceneY)
                }
            }

            Text {
                visible: PlacesController.shares.length > 0
                height: Theme.sidebarHeaderHeight
                leftPadding: Theme.sidebarPadding
                verticalAlignment: Text.AlignBottom
                bottomPadding: 6
                text: "Network"
                font.pixelSize: Theme.smallFontSize
                color: Theme.textDim
            }

            Repeater {
                model: PlacesController.shares
                delegate: SidebarItem {
                    required property var modelData
                    width: column.width
                    name: modelData.name
                    icon: Icons.forPlace(modelData.kind)
                    dimmed: !modelData.mounted
                    active: modelData.mounted && root.session?.path === modelData.path
                    onClicked: {
                        if (modelData.mounted) root.session.navigate(modelData.path)
                        else PlacesController.connectSavedShare(modelData.address)
                    }
                    onMiddleClicked: if (modelData.mounted) TabsController.openInBackground(modelData.path)
                    onUrlsDropped: (urls) => { if (modelData.mounted) OperationsController.dropUrls(urls, modelData.path) }
                    onMenuRequested: (sceneX, sceneY) => root.placeMenuRequested(modelData, sceneX, sceneY)
                }
            }
        }
    }
}
