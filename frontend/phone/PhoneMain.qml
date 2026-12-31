import QtQuick

// The window on a phone. A tap opens; a long press selects and shows the menu, and further taps then select more.
Window {
    id: window

    readonly property var session: TabsController.currentSession
    property bool selecting: false

    visible: true
    title: "ChaoticFiles"
    color: Theme.windowBg

    function endSelection() {
        selecting = false
        session.clearSelection()
    }

    function openRow(row) {
        session.click(row, Qt.NoModifier)
        const item = session.currentItem
        if (item.category === "folder") {
            session.openRow(row)
            return
        }
        session.rememberOpened(row)
        if (item.preview !== "") viewer.open()
        else {
            FileOpener.open(item.path)
            session.clearSelection()
        }
    }

    function showRowMenu(row, sceneX, sceneY) {
        session.contextClick(row)
        selecting = true
        showSelectionMenu(sceneX, sceneY)
    }

    function showSelectionMenu(sceneX, sceneY) {
        const items = session.selectedItems()
        if (items.length === 0) return
        const one = items.length === 1
        const item = session.currentItem
        const folder = one && item.category === "folder"
        const done = (action) => () => { action(); window.endSelection() }
        let entries = []
        if (session.isTrash) {
            entries = [
                {text: "Restore", icon: Icons.restoreItem, action: done(actions.restore)},
                {text: "Delete Permanently…", icon: Icons.trash, action: done(actions.deletePermanently)},
            ]
        } else {
            if (one && !folder) entries.push({text: "Open With…", icon: Icons.open, action: done(() => FileOpener.openWith(items[0]))})
            if (folder) entries.push({text: "Open in New Tab", icon: Icons.newTab, action: done(() => TabsController.openInBackground(items[0]))})
            if (session.hasSelectedFolder())
                entries.push({text: "Change Icon…", icon: Icons.palette, action: done(() => actions.changeFolderIcon(items))})
            entries.push({text: "Cut", icon: Icons.cut, action: done(actions.cut)})
            entries.push({text: "Copy", icon: Icons.copy, action: done(actions.copy)})
            if (one) entries.push({text: "Rename…", icon: Icons.rename, action: actions.rename})
            if (items.every((path) => OperationsController.isArchive(path)))
                entries.push({text: "Extract Here", icon: Icons.extract, action: done(actions.extract)})
            if (Uploader.canUpload(items)) entries.push({text: "Upload to…", icon: Icons.upload, action: done(() => Uploader.choosePlace(items))})
            entries.push({text: "Move to Trash", icon: Icons.trash, action: done(actions.moveToTrash)})
            entries.push({separator: true})
            if (folder && !PlacesController.isBookmarked(items[0]))
                entries.push({text: "Pin to Sidebar", icon: Icons.pin, action: done(() => PlacesController.addBookmark(items[0]))})
            entries.push({text: "Copy Path", icon: Icons.copy, action: done(() => session.copyPaths())})
            if (folder) entries.push({text: "Disk Usage", icon: Icons.diskUsage, action: done(() => DiskUsageController.show(items[0]))})
        }
        entries.push({text: "Select All", icon: Icons.check, action: () => session.selectAll()})
        entries.push({text: "Properties", icon: Icons.info, action: done(actions.properties)})
        menu.entries = entries
        menu.openAt(sceneX, sceneY)
    }

    function showFolderMenu(sceneX, sceneY) {
        const sort = (key, text) => ({text: text, checked: session.sortKey === key, action: () => session.sortBy(key),
                                      icon: session.sortKey !== key ? "" : session.sortAscending ? Icons.caretUp : Icons.caretDown})
        const entries = session.isTrash ? [
            {text: "Restore All…", icon: Icons.restoreItem, enabled: session.itemCount > 0, action: actions.restoreAll},
            {text: "Empty Trash…", icon: Icons.trash, enabled: session.itemCount > 0, action: actions.emptyTrash},
        ] : [
            {text: "Paste", icon: Icons.paste, enabled: ClipboardController.canPaste && session.canWrite, action: actions.paste},
            {text: "New Folder…", icon: Icons.newFolder, enabled: session.canWrite, action: actions.newFolder},
            {text: "New File…", icon: Icons.newFile, enabled: session.canWrite, action: actions.newFile},
            {text: OperationsController.undoText, icon: Icons.undo, enabled: OperationsController.canUndo, action: () => OperationsController.undo()},
        ]
        if (!session.isTrash) entries.push({text: "Disk Usage", icon: Icons.diskUsage, enabled: session.canWrite, action: () => DiskUsageController.show(session.path)})
        menu.entries = [{text: "New Tab", icon: Icons.newTab, action: () => TabsController.newTab()}, {separator: true}].concat(entries, [
            {text: "Refresh", icon: Icons.refresh, action: () => session.refresh()},
            {text: "Show Hidden Files", icon: Icons.eye, checked: SettingsController.showHidden,
             action: () => SettingsController.showHidden = !SettingsController.showHidden},
            {separator: true},
            {header: "Sort by"}, sort(0, "Name"), sort(1, "Date"), sort(2, "Type"), sort(3, "Size"),
        ])
        menu.openAt(sceneX, sceneY)
    }

    function showPlaceMenu(place, sceneX, sceneY) {
        if (place.kind === "bookmark")
            menu.entries = [{text: "Unpin", icon: Icons.close, action: () => PlacesController.removeBookmark(place.path)}]
        else if (place.kind === "network") {
            const entries = [place.mounted
                ? {text: "Disconnect", icon: Icons.eject, action: () => PlacesController.disconnectShare(place.uri)}
                : {text: "Connect", icon: Icons.network, action: () => PlacesController.connectSavedShare(place.address)}]
            if (place.remembered)
                entries.push({text: "Forget Server", icon: Icons.close, action: () => PlacesController.forgetShare(place.address)})
            menu.entries = entries
        } else if (place.kind === "trash")
            menu.entries = [{text: "Empty Trash…", icon: Icons.trash, action: actions.emptyTrash}]
        else return
        menu.openAt(sceneX, sceneY)
    }

    Connections {
        target: StorageAccess
        function onGrantedChanged() { window.session.refresh() }
    }
    Connections {
        target: window.session
        function onLocationChanged() { window.selecting = false }
        function onSelectionChanged() { if (window.session.selectedCount === 0) window.selecting = false }
    }
    Connections {
        target: TabsController
        function onMessage(text) { toast.show(text) }
    }
    Connections {
        target: OperationsController
        function onMessage(text) { toast.show(text) }
        function onOperationFinished() { window.session.refresh() }
    }
    Connections {
        target: PlacesController
        function onMounted(path) { if (!Uploader.takeServer(path)) window.session.navigate(path) }
        function onProblem(title, text) { actions.showError(title, text) }
        function onMessage(text) { toast.show(text) }
    }
    Connections {
        target: Uploader
        function onOpenChanged() {
            if (!Uploader.open) return
            sidebar.close()
            menu.close()
            settings.visible = false
            if (viewer.visible) viewer.close()
        }
    }
    Connections {
        target: FileOpener
        function onFailed(title, text) { actions.showError(title, text) }
    }

    Item {
        id: screen
        anchors.fill: parent
        anchors.topMargin: parent.SafeArea.margins.top
        anchors.bottomMargin: parent.SafeArea.margins.bottom
        anchors.leftMargin: parent.SafeArea.margins.left
        anchors.rightMargin: parent.SafeArea.margins.right
        focus: true
        Keys.onBackPressed: (event) => {
            event.accepted = true
            if (viewer.visible) viewer.close()
            else if (Uploader.open) Uploader.back()
            else if (settings.visible) settings.visible = false
            else if (searchBar.open) searchBar.stop()
            else if (window.selecting) window.endSelection()
            else if (window.session.canGoBack) window.session.goBack()
            else event.accepted = false
        }

        PhoneTopBar {
            id: topBar
            width: parent.width
            visible: !searchBar.open
            session: window.session
            selecting: window.selecting
            onPlacesClicked: sidebar.open()
            onSearchClicked: searchBar.start()
            onSelectionEnded: window.endSelection()
            onTabLeaving: window.endSelection()
            onMenuRequested: (sceneX, sceneY) => window.selecting ? window.showSelectionMenu(sceneX, sceneY) : window.showFolderMenu(sceneX, sceneY)
        }
        PhoneSearchBar {
            id: searchBar
            width: parent.width
            session: window.session
            onFinished: screen.forceActiveFocus()
        }
        Item {
            id: header
            width: parent.width
            height: searchBar.open ? searchBar.height : topBar.height
        }
        Repeater {                                  // one list for each tab, so each stays where it was
            model: TabsController
            delegate: PhoneFileList {
                required property bool isCurrent
                anchors.top: header.bottom
                anchors.bottom: screen.bottom
                width: screen.width
                visible: StorageAccess.granted && isCurrent
                selecting: isCurrent && window.selecting
                endSpace: uploadButton.visible ? uploadButton.height + 2 * Theme.phonePadding : 0
                onOpened: (row) => window.openRow(row)
                onMenuRequested: (row, sceneX, sceneY) => window.showRowMenu(row, sceneX, sceneY)
            }
        }
        AccessPage {
            anchors.top: header.bottom
            anchors.bottom: parent.bottom
            width: parent.width
            visible: !StorageAccess.granted
        }
        ProgressLine {
            anchors.top: header.bottom
            width: parent.width
            progress: FileOpener.progress
            loading: StorageAccess.granted && window.session.loading
        }
        UploadButton {
            id: uploadButton
            anchors.right: parent.right
            anchors.rightMargin: Theme.phonePadding
            anchors.bottom: operations.top
            anchors.bottomMargin: operations.height > 0 ? Theme.phonePadding / 2 : 0
            visible: window.session.onServer && !window.selecting
            onClicked: Uploader.chooseFiles(window.session.path)
        }
        OperationsPanel {
            id: operations
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Theme.phonePadding
        }
        Rectangle {
            id: toast
            function show(text) { label.text = text; hide.restart() }
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 2 * Theme.phonePadding
            width: Math.min(label.implicitWidth, parent.width - 4 * Theme.phonePadding) + 2 * Theme.phonePadding
            height: label.height + 2 * Theme.menuRowPadding
            radius: Theme.menuRadius
            color: Theme.menuBg
            border.color: Theme.menuBorder
            visible: hide.running
            Text {
                id: label
                anchors.centerIn: parent
                width: parent.width - 2 * Theme.phonePadding
                horizontalAlignment: Text.AlignHCenter
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                font.pixelSize: Theme.phoneSmallFontSize
                color: Theme.text
            }
            Timer { id: hide; interval: Theme.messageMs }
        }
        PhoneSettings {
            id: settings
            anchors.fill: parent
            visible: false
            onClosed: visible = false
        }
        PhonePicker {
            anchors.fill: parent
            visible: Uploader.open
            onConnectRequested: actions.connectToServer()
        }
    }

    PhoneViewer {
        id: viewer
        anchors.fill: parent
        session: window.session
        onClosed: window.session.clearSelection()
    }
    PhoneSidebar {
        id: sidebar
        onAboutToShow: searchBar.putKeyboardAway()
        dragMargin: viewer.visible || settings.visible || Uploader.open ? 0 : window.width     // a swipe anywhere on the list
        session: window.session
        onSettingsRequested: settings.visible = true
        onConnectRequested: actions.connectToServer()
        onPlaceMenuRequested: (place, sceneX, sceneY) => window.showPlaceMenu(place, sceneX, sceneY)
    }
    FileActions {
        id: actions
        session: window.session
        onDialogClosed: screen.forceActiveFocus()
    }
    DiskUsageDialog {
        onClosed: screen.forceActiveFocus()
        onGoToFolder: (folder) => window.session.navigate(folder)
    }
    PropertiesDialog { onClosed: screen.forceActiveFocus() }
    PhoneUpdateDialog { onClosed: screen.forceActiveFocus() }
    PopupMenu { id: menu }
}
