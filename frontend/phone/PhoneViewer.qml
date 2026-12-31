import QtQuick

// Shows a file over the whole screen, with the views of quick look. A swipe goes to the file of the same kind before
// or after it, which comes in beside it under the finger. A picture closes when it is pulled down.
Rectangle {
    id: root

    property var session
    readonly property var item: session ? session.currentItem : ({})
    property real volume: 1
    signal closed()

    property int turn: 0                     // moves on by one with every file, so a page that slid in stays loaded
    property real shift: 0                   // how far the pages are from their places
    property int step: 0                     // where the slide goes: 1 to the next file, -1 to the one before, 0 back
    property real pull: 0                    // how far the picture is pulled down
    readonly property real black: pull > 0 ? Math.max(0, 1 - pull / (height * Theme.phonePullFade)) : 1
    readonly property real pageStep: width + Theme.quickLookPageGap
    readonly property var current: pages.count === 3 ? pages.itemAt(slot(0)) : null

    function open() {
        visible = true
        fill()
    }
    function close() {
        slide.stop()
        fall.stop()
        step = 0
        shift = 0
        pull = 0
        visible = false
        fill()
        closed()
    }
    function slot(place) { return ((place + 1 + turn) % 3 + 3) % 3 }
    function hasFile(place) { return (pages.itemAt(slot(place)).item.path ?? "") !== "" }

    function fill() {
        if (visible && !item.preview) {
            close()
            return
        }
        for (const place of [0, 1, -1])
            pages.itemAt(slot(place)).item = !visible ? {} : place === 0 ? item : session.sameKindItem(place)
    }

    function settle() {
        const went = step
        step = 0
        turn += went
        shift = 0
        if (went !== 0) session.stepToSameKind(went)
    }

    visible: false
    color: Qt.alpha(Theme.quickLookBg, black)

    MouseArea { anchors.fill: parent }          // nothing below is meant
    Connections {
        target: root.session
        enabled: root.visible
        function onSelectionChanged() { root.fill() }
    }

    DragHandler {
        id: swipe
        target: null
        yAxis.enabled: false
        enabled: !(root.current?.dragging ?? false) && !(root.current?.zoom?.zoomed ?? false) && !pinching && root.pull === 0
        readonly property bool pinching: root.current?.zoom?.pinching ?? false
        onTranslationChanged: {
            if (!active) return
            const way = translation.x
            root.shift = root.hasFile(way < 0 ? 1 : -1) ? way : way * Theme.phoneEndDrag
        }
        onActiveChanged: {
            if (active) {
                if (slide.running) {
                    slide.stop()
                    root.settle()
                }
                return
            }
            const to = root.shift < 0 ? 1 : -1
            root.step = !pinching && Math.abs(root.shift) > Theme.phoneSwipe && root.hasFile(to) ? to : 0
            slide.to = -root.step * root.pageStep
            slide.start()
        }
    }
    DragHandler {
        id: down
        target: null
        xAxis.enabled: false
        enabled: root.current?.kind === "image" && !(root.current.zoom?.zoomed ?? false) && !swipe.pinching && root.shift === 0
        onTranslationChanged: if (active) root.pull = Math.max(0, translation.y)
        onActiveChanged: {
            fall.stop()
            if (active) return
            fall.to = !swipe.pinching && root.pull > Theme.phoneSwipe ? root.height : 0
            fall.start()
        }
    }
    NumberAnimation {
        id: fall
        target: root
        property: "pull"
        duration: Theme.slideMs
        easing.type: Easing.OutCubic
        onFinished: if (to > 0) root.close()
    }
    NumberAnimation {
        id: slide
        target: root
        property: "shift"
        duration: Theme.slideMs
        easing.type: Easing.OutCubic
        onFinished: root.settle()
    }

    Item {
        id: header
        opacity: root.black
        y: root.SafeArea.margins.top
        width: parent.width
        height: Theme.phoneBarHeight
        Text {
            id: close
            width: Theme.phoneBarHeight
            height: parent.height
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            text: Icons.back
            font.family: Icons.fontFamily
            font.pixelSize: Theme.phoneIconSize
            color: Theme.quickLookText
            TapHandler { onTapped: root.close() }
        }
        Column {
            anchors.left: close.right
            anchors.right: other.left
            anchors.verticalCenter: parent.verticalCenter
            Text {
                width: parent.width
                text: root.item.name ?? ""
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                font.pixelSize: Theme.phoneFontSize
                color: Theme.quickLookText
            }
            Text {
                width: parent.width
                text: [(root.current?.details.width ?? 0) > 0 ? root.current.details.width + " × " + root.current.details.height : "",
                       root.item.size ?? ""].filter((part) => part).join("   ·   ")
                elide: Text.ElideRight
                font.pixelSize: Theme.phoneSmallFontSize
                color: Theme.quickLookMuted
            }
        }
        Text {
            id: other
            anchors.right: parent.right
            width: Theme.phoneBarHeight
            height: parent.height
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            text: Icons.open
            font.family: Icons.fontFamily
            font.pixelSize: Theme.phoneIconSize
            color: Theme.quickLookText
            TapHandler { onTapped: FileOpener.openWith(root.item.path) }
        }
    }

    Repeater {
        id: pages
        model: 3
        delegate: PhoneViewerPage {
            required property int index
            readonly property int place: ((index - root.turn) % 3 + 3) % 3 - 1

            x: Theme.toolbarMargin + place * root.pageStep + root.shift
            transform: Translate { y: root.pull }
            anchors.top: header.bottom
            anchors.bottom: root.bottom
            anchors.bottomMargin: root.SafeArea.margins.bottom + Theme.toolbarMargin
            width: root.width - 2 * Theme.toolbarMargin
            active: root.visible && place === 0
            volume: root.volume
            onVolumePicked: (picked) => root.volume = picked
        }
    }
    ProgressLine {
        anchors.top: header.bottom
        width: parent.width
        progress: FileOpener.progress >= 0 ? FileOpener.progress : root.current?.progress ?? -1
        loading: root.current?.loading ?? false
    }
}
