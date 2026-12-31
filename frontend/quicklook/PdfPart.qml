import QtQuick

// The part of a zoomed PDF page that is on screen, drawn as sharp as the screen allows. The one before stays until the
// next is ready.
Item {
    id: root

    property string page: ""                 // the start of the address, up to the part
    property string path: ""
    property int front: 0

    function show(whole, part, scale) {
        const next = pictures.itemAt(1 - front)
        next.x = part.x / scale
        next.y = part.y / scale
        next.width = part.width / scale
        next.height = part.height / scale
        next.source = "image://preview/pdfpart/" + page + "/" + [whole.width, whole.height, part.x, part.y, part.width, part.height].join(",")
                    + "/" + encodeURIComponent(path)
    }
    function clear() {
        for (const index of [0, 1]) pictures.itemAt(index).source = ""
    }

    Repeater {
        id: pictures
        model: 2
        delegate: Image {
            required property int index
            visible: index === root.front && status === Image.Ready
            asynchronous: true
            cache: false
            onStatusChanged: {
                if (status !== Image.Ready || index === root.front) return
                root.front = index
                pictures.itemAt(1 - index).source = ""
            }
        }
    }
}
