import QtQuick

// One file in the viewer. The pages of the files before and after it are beside it, out of sight until a swipe.
Item {
    id: root

    property var item: ({})
    property bool active: false              // it is the one being looked at
    property real volume: 1
    signal volumePicked(real volume)

    readonly property string kind: item.preview ?? ""
    readonly property bool playable: kind === "video" || kind === "audio"
    readonly property bool dragging: media.item?.dragging ?? false
    readonly property var details: kind === "image" && fetcher.file !== "" ? PreviewController.imageDetails(fetcher.file) : ({})
    readonly property var zoom: kind === "image" ? picture.zoom : kind === "pdf" ? pdf.zoom : null
    onActiveChanged: if (!active) zoom?.reset()

    readonly property real progress: fetcher.file === "" ? fetcher.progress : -1
    readonly property bool loading: (kind === "image" && picture.status === Image.Loading) || pdf.loading

    FileFetcher {
        id: fetcher
        path: root.kind !== "" ? root.item.path : ""
        ahead: !root.active
    }

    PictureLook {
        id: picture
        anchors.fill: parent
        visible: root.kind === "image"
        details: root.details
    }
    Text {
        anchors.centerIn: parent
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        visible: text !== ""
        text: fetcher.problem !== "" ? fetcher.problem
            : fetcher.progress >= 0 && fetcher.file === "" ? "Downloading… " + Math.floor(fetcher.progress * 100) + "%"
            : root.kind === "image" && picture.status === Image.Error ? "This image cannot be shown." : ""
        font.pixelSize: Theme.phoneFontSize
        color: Theme.quickLookMuted
    }
    TextLook {
        anchors.fill: parent
        visible: root.kind === "text"
        path: root.kind === "text" ? fetcher.file : ""
    }
    PdfLook {
        id: pdf
        anchors.fill: parent
        visible: root.kind === "pdf"
        path: root.kind === "pdf" ? fetcher.file : ""
    }
    Loader {
        id: media
        anchors.fill: parent
        active: root.playable && fetcher.file !== ""
        source: "../quicklook/MediaLook.qml"
        onLoaded: {
            item.volumeAbove = Qt.binding(() => root.height > root.width)
            item.active = Qt.binding(() => root.active)
            item.isVideo = Qt.binding(() => root.kind === "video")
            item.volume = Qt.binding(() => root.volume)
            item.still = Qt.binding(() => root.kind === "video" ? "image://thumb/video/" + encodeURIComponent(fetcher.file) : "")
            item.path = Qt.binding(() => root.playable ? fetcher.file : "")
            item.volumePicked.connect(root.volumePicked)
        }
    }
}
