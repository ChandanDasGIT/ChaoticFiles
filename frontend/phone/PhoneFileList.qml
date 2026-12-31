import QtQuick

Rectangle {
    id: root

    required property var session
    property bool selecting: false
    property bool ticking: false             // every row has a box to tick
    property bool foldersOnly: false         // files are only shown to know the place
    property int endSpace: 0                 // room for a button over the last rows
    signal opened(int row)
    signal ticked(int row)
    signal menuRequested(int row, real sceneX, real sceneY)

    readonly property bool gridMode: (session?.viewMode ?? 0) === 1 && !ticking && !foldersOnly
    readonly property var view: gridMode ? grid : list

    color: Theme.windowBg

    // a change on the disk replaces the rows; the list stays where it was
    Connections {
        target: root.session
        property real place: 0
        function onAboutToRefresh() { place = root.view.contentY }
        function onRefreshed() { root.view.contentY = place; root.view.returnToBounds() }
    }

    Timer {
        id: moment                          // no "Loading…" for a folder that opens straight away
        interval: Theme.loadingDelayMs
    }
    Connections {
        target: root.session
        function onLocationChanged() { moment.restart() }
    }

    ListView {
        id: list
        anchors.fill: parent
        clip: true
        visible: !root.gridMode
        model: root.gridMode ? null : root.session.model
        footer: Item { height: root.endSpace }
        delegate: PhoneFileRow {
            selecting: root.selecting
            ticking: root.ticking
            faded: root.foldersOnly && !isDirectory
            onTicked: root.ticked(index)
            showsPlace: root.session.headerKind !== 0
            onTapped: root.selecting ? root.session.click(index, Qt.ControlModifier) : root.opened(index)
            onHeld: (sceneX, sceneY) => root.menuRequested(index, sceneX, sceneY)
        }
    }
    GridView {
        id: grid
        anchors.fill: parent
        anchors.leftMargin: Theme.phoneRowMargin
        anchors.rightMargin: Theme.phoneRowMargin
        clip: true
        visible: root.gridMode
        model: root.gridMode ? root.session.model : null
        cellWidth: width / Math.max(1, Math.floor(width / (root.session.gridSize + 2 * Theme.gridPadding)))
        cellHeight: root.session.gridSize + Theme.gridTextHeight
        footer: Item { height: root.endSpace }
        delegate: PhoneFileCell {
            imageSize: root.session.gridSize
            selecting: root.selecting
            onTapped: root.selecting ? root.session.click(index, Qt.ControlModifier) : root.opened(index)
            onHeld: (sceneX, sceneY) => root.menuRequested(index, sceneX, sceneY)
        }
    }
    Text {
        anchors.centerIn: parent
        width: parent.width - 2 * Theme.phonePadding
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        visible: root.session.itemCount === 0 && !(root.session.loading && moment.running)
        text: root.session.loading ? "Loading…" : root.session.error !== "" ? root.session.error
            : root.session.isSearching ? "Nothing was found." : "This folder is empty."
        font.pixelSize: Theme.phoneFontSize
        color: Theme.textMuted
    }
}
