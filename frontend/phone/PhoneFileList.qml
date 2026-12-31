import QtQuick

Rectangle {
    id: root

    property var session
    property bool selecting: false
    signal opened(int row)
    signal menuRequested(int row, real sceneX, real sceneY)

    color: Theme.windowBg

    // a change on the disk replaces the rows; the list stays where it was
    Connections {
        target: root.session
        property real place: 0
        function onAboutToRefresh() { place = list.contentY }
        function onRefreshed() { list.contentY = place; list.returnToBounds() }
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
        model: root.session.model
        delegate: PhoneFileRow {
            selecting: root.selecting
            showsPlace: root.session.headerKind !== 0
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
