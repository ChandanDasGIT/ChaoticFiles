import QtQuick

// One file in quick look. The pages of the files before and after it are beside it, out of sight until a slide.
Item {
    id: root

    property var item: ({})
    property bool active: false              // it is the one being looked at
    property real volume: 1
    signal volumePicked(real volume)

    readonly property string kind: item.preview ?? ""
    readonly property string path: item.path ?? ""
    readonly property bool isImage: kind === "image"
    readonly property bool isMedia: kind === "video" || kind === "audio"
    readonly property bool ready: path !== "" && (active || PreviewController.canReadAhead(path))
    readonly property var reader: kind === "text" ? text : kind === "pdf" ? pdf : null
    readonly property var details: isImage && ready ? PreviewController.imageDetails(path) : ({})
    readonly property var zoom: isImage ? picture.zoom : kind === "pdf" ? pdf.zoom : null
    readonly property bool loading: (isImage && picture.status === Image.Loading) || pdf.loading

    onActiveChanged: if (!active) zoom?.reset()

    // from `item` alone: `kind` and `path` change one after the other, and a view must not open the file before
    function pathFor(preview) { return ready && item.preview === preview ? item.path : "" }

    PictureLook {
        id: picture
        anchors.fill: parent
        visible: root.isImage
        details: root.details
    }

    TextLook {
        id: text
        anchors.fill: parent
        anchors.topMargin: Theme.quickLookCloseMargin + Theme.toolbarButtonSize - Theme.quickLookMargin      // below the close button
        visible: root.kind === "text"
        path: root.pathFor("text")
    }
    PdfLook {
        id: pdf
        anchors.fill: text
        visible: root.kind === "pdf"
        path: root.pathFor("pdf")
    }
    Loader {
        anchors.fill: text
        active: root.isMedia
        source: "MediaLook.qml"
        onLoaded: {
            item.active = Qt.binding(() => root.active)
            item.isVideo = Qt.binding(() => root.item.preview === "video")
            item.volume = Qt.binding(() => root.volume)
            item.still = Qt.binding(() => root.pathFor("video") !== "" ? "image://thumb/video/" + encodeURIComponent(root.path) : "")
            item.path = Qt.binding(() => root.pathFor(root.item.preview))
            item.volumePicked.connect(root.volumePicked)
        }
    }

    Text {
        anchors.centerIn: parent
        visible: root.isImage && picture.status !== Image.Ready
        text: picture.status === Image.Error ? "This image cannot be shown." : Icons.fileImage
        font.family: picture.status === Image.Error ? Theme.fontFamily : Icons.fontFamily
        font.pixelSize: picture.status === Image.Error ? Theme.fontSize : Theme.quickLookIconSize
        color: Theme.quickLookMuted
    }
}
