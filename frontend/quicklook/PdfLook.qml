import QtQuick
import QtQuick.Controls.Basic

// A PDF in quick look: all pages below each other, each one as large as fits.
Item {
    id: root

    property alias path: file.path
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
        anchors.fill: parent
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        spacing: Theme.quickLookPageGap
        cacheBuffer: Math.max(0, height)                         // the next page is ready before it is reached
        model: file.pages
        ScrollBar.vertical: ThinScrollBar { minimumSize: Theme.quickLookHandleSize }

        delegate: Item {
            id: page
            required property var modelData
            required property int index
            readonly property real fit: Math.min((list.width - 2 * Theme.scrollbarWidth) / modelData.width, list.height / modelData.height)
            width: list.width
            height: Math.round(modelData.height * fit)

            Rectangle {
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
            }
        }
    }

    Text {
        anchors.centerIn: parent
        text: file.problem
        font.pixelSize: Theme.fontSize
        color: Theme.quickLookMuted
    }
}
