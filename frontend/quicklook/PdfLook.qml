import QtQuick
import QtQuick.Controls.Basic

// A PDF in quick look: all pages below each other, each one as large as fits, and larger when zoomed in.
Item {
    id: root

    property alias path: file.path
    readonly property alias zoom: zoom
    readonly property real widest: file.pages.reduce((most, page) => Math.max(most, page.width * fitOf(page)), 0)
    signal settled()                         // nothing moved for a moment

    onPathChanged: zoom.reset()

    function fitOf(page) { return Math.min((width - 2 * Theme.scrollbarWidth) / page.width, height / page.height) }

    readonly property bool loading: path !== "" && file.pages.length === 0 && file.problem === ""

    function scrollRows(count) { scrollBy(count * Theme.rowHeight) }
    function scrollPages(count) { scrollBy(count * (list.height + list.spacing)) }
    function toStart() { list.cancelFlick(); list.positionViewAtBeginning() }
    function toEnd() { list.cancelFlick(); list.positionViewAtEnd() }

    function scrollBy(distance) {
        list.cancelFlick()
        list.contentY += distance
        list.returnToBounds()
    }

    PdfPreviewModel { id: file }

    ListView {
        id: list
        width: root.width / zoom.level
        height: root.height / zoom.level
        scale: zoom.level
        transformOrigin: Item.TopLeft
        contentWidth: zoom.extent.width
        flickableDirection: zoom.zoomed ? Flickable.HorizontalAndVerticalFlick : Flickable.VerticalFlick
        interactive: !zoom.pinching
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        spacing: Theme.quickLookPageGap
        cacheBuffer: Math.max(0, root.height)                         // the next page is ready before it is reached
        model: file.pages
        ScrollBar.vertical: bar
        onContentXChanged: rest.restart()
        onContentYChanged: rest.restart()

        delegate: Item {
            id: page
            required property var modelData
            required property int index
            readonly property real fit: root.fitOf(modelData)
            width: list.contentWidth
            height: Math.round(modelData.height * fit)

            Rectangle {
                id: paper
                anchors.centerIn: parent
                width: Math.round(page.modelData.width * page.fit)
                height: parent.height
                color: Theme.quickLookPaper

                Image {
                    anchors.fill: parent
                    asynchronous: true
                    cache: false
                    sourceSize.width: Math.round(width * Screen.devicePixelRatio)
                    sourceSize.height: Math.round(height * Screen.devicePixelRatio)
                    source: width > 0 && height > 0 ? "image://preview/pdf/" + (page.index + 1) + "/" + encodeURIComponent(root.path) : ""
                }
                PdfPart {
                    id: sharp
                    page: page.index + 1
                    path: root.path
                }
                Connections {
                    target: root
                    function onSettled() {
                        const scale = zoom.level * Screen.devicePixelRatio
                        const part = zoom.part(Qt.rect(page.x + paper.x, page.y, paper.width, paper.height),
                                               Qt.rect(list.contentX, list.contentY, list.width, list.height), scale)
                        if (zoom.zoomed && part.width > 0 && part.height > 0)
                            sharp.show(Qt.size(Math.round(paper.width * scale), Math.round(paper.height * scale)), part, scale)
                        else sharp.clear()
                    }
                }
            }
        }
    }

    ThinScrollBar {                          // beside the list, so it keeps its size
        id: bar
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        minimumSize: Theme.quickLookHandleSize
        z: 1
    }
    ZoomInput {
        id: zoom
        anchors.fill: parent
        enabled: file.pages.length > 0
        view: list
        endless: true
        content: Qt.size(root.widest, 0)
        onLevelChanged: rest.restart()
    }
    Timer {
        id: rest
        interval: Theme.zoomRestMs
        onTriggered: root.settled()
    }

    Text {
        anchors.centerIn: parent
        text: file.problem
        font.pixelSize: Theme.fontSize
        color: Theme.quickLookMuted
    }
}
