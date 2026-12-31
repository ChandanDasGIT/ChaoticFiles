import QtQuick
import QtQuick.Controls.Basic

// A text file in quick look, all of it, with long lines wrapped. The list holds the rows around the reader only
// (see TextPreviewModel), so the scrollbar counts rows of the file and not the height of the list.
Item {
    id: root

    property alias path: rows.path

    function scrollRows(count) { scrollBy(count * metrics.lineSpacing) }
    function scrollPages(count) { scrollBy(count * (list.height - metrics.lineSpacing)) }
    function toStart() { showRow(0) }
    function toEnd() {
        rows.moveTo(rows.totalRows)
        list.positionViewAtEnd()
        updateBar()
    }

    function scrollBy(distance) {
        list.cancelFlick()
        list.contentY += distance
        list.returnToBounds()
        settle()
    }

    // the row of the file at the top, with how much of it is already scrolled away as the fraction
    function topRow() {
        const index = list.indexAt(0, list.contentY)
        const item = list.itemAtIndex(index)
        return item ? rows.firstRow + index + (list.contentY - item.y) / item.height : 0
    }

    function showRow(row) {
        rows.moveTo(row)
        const index = Math.floor(row) - rows.firstRow
        list.positionViewAtIndex(index, ListView.Beginning)
        const item = list.itemAtIndex(index)
        if (item) list.contentY = item.y + (row - Math.floor(row)) * item.height
        list.returnToBounds()
        updateBar()
    }

    // called once the view stands still: gets rows from further on when it is close to the last ones it has
    function settle() {
        const row = topRow()
        if (rows.moveTo(row)) showRow(row)
        updateBar()
    }

    function updateBar() {
        if (bar.pressed || rows.totalRows === 0) return
        const top = topRow()
        const bottom = list.indexAt(0, list.contentY + list.height - 1)
        const end = bottom < 0 ? rows.totalRows : rows.firstRow + bottom + 1
        bar.size = Math.min(1, (end - top) / rows.totalRows)
        bar.position = Math.min(top / rows.totalRows, 1 - bar.size)
    }

    TextPreviewModel {
        id: rows
        onRowsChanged: Qt.callLater(root.updateBar)
    }
    FontMetrics {
        id: metrics
        font.family: Theme.monoFontFamily
        font.pixelSize: Theme.fontSize
    }

    ListView {
        id: list
        anchors.fill: parent
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: rows
        onContentYChanged: root.updateBar()
        onMovementEnded: root.settle()

        delegate: Text {
            required property string line
            width: ListView.view.width - Theme.scrollbarWidth
            text: line
            textFormat: Text.PlainText
            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
            font.family: Theme.monoFontFamily
            font.pixelSize: Theme.fontSize
            color: Theme.quickLookText
        }
    }

    ThinScrollBar {
        id: bar
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        orientation: Qt.Vertical
        minimumSize: Theme.quickLookHandleSize
        onPositionChanged: if (pressed) root.showRow(position * rows.totalRows)
    }

    Text {
        anchors.centerIn: parent
        text: rows.problem
        font.pixelSize: Theme.fontSize
        color: Theme.quickLookMuted
    }
}
