import QtQuick

// Space on an image, a text file, a PDF, a video or a song: shows it full screen, on the monitor the app is on. It follows the selection while
// it is open. Space, Esc or the close button in the corner closes it. Left and Right go to the file of the same kind
// before or after it, which slides in from that side; so do Up and Down for an image, but in a text or a PDF they scroll, and for a video or a song
// they change the volume.
// Small pictures are shown at their own size, never blown up; big ones are loaded at the size they are shown.
Window {
    id: root

    property var session
    readonly property var item: session ? session.currentItem : ({})
    property real volume: 1

    property int turn: 0                     // moves on by one with every file, so a page that slid in stays loaded
    property real shift: 0                   // how far the pages are from their places
    property int step: 0                     // where the slide goes: 1 to the next file, -1 to the one before
    readonly property real pageStep: width + Theme.quickLookPageGap
    readonly property var current: pages.count === 3 ? pages.itemAt(slot(0)) : null
    readonly property var reader: current?.reader ?? null
    readonly property var details: current?.details ?? ({})

    function toggle() {
        if (visible) close()
        else if (item.preview) { volume = 1; openFullScreen() }
    }

    // Some desktops (Hyprland, for one) ignore full screen asked for while a window is still opening, so it
    // opens screen-sized and asks once its first frame is drawn. That works on every desktop, X11 or Wayland.
    property bool fullScreenPending: false
    function openFullScreen() {
        if (transientParent) screen = transientParent.screen
        width = screen.width
        height = screen.height
        fullScreenPending = true
        showNormal()                            // not straight to full screen: see above
        requestActivate()
    }
    onFrameSwapped: if (fullScreenPending) { fullScreenPending = false; showFullScreen() }

    onVisibleChanged: {
        if (!visible) finishSlide()
        fill()
    }
    Connections {
        target: root.session
        enabled: root.visible
        function onSelectionChanged() { root.fill() }
    }

    function slot(place) { return ((place + 1 + turn) % 3 + 3) % 3 }

    function fill() {
        const looked = visible ? session.currentItem : {}
        if (visible && !looked.preview) {       // the selection moved to something else, or the file was deleted
            close()
            return
        }
        for (const place of [0, 1, -1])
            pages.itemAt(slot(place)).item = !visible ? {} : place === 0 ? looked : session.sameKindItem(place)
    }

    function slideTo(way) {
        finishSlide()                           // a key pressed during a slide ends it, so every press counts
        if (!pages.itemAt(slot(way)).item.path) return
        step = way
        slide.to = -way * pageStep
        slide.start()
    }
    function finishSlide() {
        slide.stop()
        if (step === 0) return
        const went = step
        step = 0
        turn += went
        shift = 0
        session.stepToSameKind(went)
    }
    NumberAnimation {
        id: slide
        target: root
        property: "shift"
        duration: Theme.slideMs
        easing.type: Easing.OutCubic
        onFinished: root.finishSlide()
    }

    function upOrDown(step) {
        if (reader) reader.scrollRows(step * Theme.wheelRows)
        else if (current?.isMedia) volume = PreviewController.steppedVolume(volume, -step)
        else slideTo(step)
    }

    title: (item.name ?? "") + " — Quick Look"
    color: Theme.quickLookBg

    Item {
        anchors.fill: parent
        anchors.margins: Theme.quickLookMargin
        focus: true
        Keys.onPressed: (event) => {
            switch (event.key) {
            case Qt.Key_Space:
            case Qt.Key_Escape: if (!event.isAutoRepeat) root.close(); break
            case Qt.Key_Left:  root.slideTo(-1); break
            case Qt.Key_Right: root.slideTo(1); break
            case Qt.Key_Up:    root.upOrDown(-1); break
            case Qt.Key_Down:  root.upOrDown(1); break
            case Qt.Key_Plus:
            case Qt.Key_Equal: root.current?.zoom?.step(1); break
            case Qt.Key_Minus: root.current?.zoom?.step(-1); break
            case Qt.Key_0:     root.current?.zoom?.reset(); break
            case Qt.Key_PageUp:   root.reader?.scrollPages(-1); break
            case Qt.Key_PageDown: root.reader?.scrollPages(1); break
            case Qt.Key_Home:     root.reader?.toStart(); break
            case Qt.Key_End:      root.reader?.toEnd(); break
            default: return
            }
            event.accepted = true
        }

        Item {
            id: area
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: caption.top
            anchors.bottomMargin: Theme.quickLookCaptionGap

            Repeater {
                id: pages
                model: 3
                delegate: QuickLookPage {
                    required property int index
                    readonly property int place: ((index - root.turn) % 3 + 3) % 3 - 1

                    x: place * root.pageStep + root.shift
                    width: area.width
                    height: area.height
                    active: root.visible && place === 0
                    volume: root.volume
                    onVolumePicked: (picked) => root.volume = picked
                }
            }
        }

        Text {
            id: caption
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            horizontalAlignment: Text.AlignHCenter
            text: [(root.details.width ?? 0) > 0 ? root.details.width + " × " + root.details.height : "",
                   root.item.size ?? ""].filter((part) => part).join("   ·   ")
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
            font.pixelSize: Theme.smallFontSize
            color: Theme.quickLookMuted
        }
    }

    ProgressLine {
        width: parent.width
        loading: root.current?.loading ?? false
    }

    // the way out for the mouse, as a full screen window has no title bar
    Rectangle {
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: Theme.quickLookCloseMargin
        width: Theme.toolbarButtonSize
        height: Theme.toolbarButtonSize
        radius: Theme.controlRadius
        color: closeArea.containsMouse ? Theme.quickLookHoverBg : "transparent"

        Text {
            anchors.centerIn: parent
            text: Icons.close
            font.family: Icons.fontFamily
            font.pixelSize: Theme.iconSize
            color: closeArea.containsMouse ? Theme.quickLookText : Theme.quickLookMuted
        }
        MouseArea {
            id: closeArea
            anchors.fill: parent
            hoverEnabled: true
            onClicked: root.close()
        }
    }
}
