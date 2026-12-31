import QtQuick
import QtMultimedia

// A video or a song in quick look, playing at once. The controls of a video hide while the mouse rests.
// QuickLook loads this by its file name, so Qt Multimedia is only loaded when something is played.
Item {
    id: root

    property string path: ""
    property bool isVideo: false
    property real volume: 1
    property bool active: true               // the phone sets it to false for a file that is only sliding by
    property bool volumeAbove: false         // the volume in a row of its own, where there is little width
    property string still: ""                // shown until the video itself is there
    readonly property bool dragging: seek.pressed || loudness.pressed
    signal volumePicked(real volume)

    readonly property bool failed: player.error !== MediaPlayer.NoError
    property bool awake: true

    MediaPlayer {
        id: player
        source: root.path === "" || !root.active ? "" : PreviewController.fileUrl(root.path)
        videoOutput: video
        audioOutput: AudioOutput { volume: root.volume }
        onSourceChanged: if (root.path !== "" && root.active) play()
    }

    onActiveChanged: { awake = true; idle.restart() }

    HoverHandler {
        margin: Theme.quickLookMargin
        onPointChanged: { root.awake = true; idle.restart() }
    }
    TapHandler { onTapped: { root.awake = true; idle.restart() } }
    Timer {
        id: idle
        interval: Theme.quickLookIdleMs
        running: true
        onTriggered: root.awake = false
    }

    Item {
        id: stage
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: controls.top
        anchors.bottomMargin: Theme.quickLookCaptionGap

        VideoOutput {
            id: video
            anchors.fill: parent
            visible: root.isVideo && !root.failed
        }
        Image {
            anchors.fill: parent
            visible: root.isVideo && !root.failed && player.position === 0
            asynchronous: true
            fillMode: Image.PreserveAspectFit
            source: root.still
        }
        Image {
            id: cover
            anchors.centerIn: parent
            readonly property real fit: Math.min(1, Math.min(Theme.quickLookCoverSize, parent.width, parent.height)
                                                    / Math.max(1, sourceSize.width, sourceSize.height))
            width: sourceSize.width * fit
            height: sourceSize.height * fit
            visible: !root.isVideo && !root.failed
            cache: false
            source: !root.isVideo && root.path !== "" && SettingsController.showAlbumArt
                    ? "image://preview/cover/0/" + encodeURIComponent(root.path) : ""
        }
        Text {
            anchors.centerIn: parent
            visible: cover.visible && cover.status !== Image.Loading && cover.sourceSize.width <= 0
            text: Icons.music
            font.family: Icons.fontFamily
            font.pixelSize: Theme.quickLookIconSize
            color: Theme.quickLookMuted
        }
        Text {
            anchors.centerIn: parent
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            visible: root.failed
            text: "This file cannot be played.\n" + player.errorString
            textFormat: Text.PlainText
            font.pixelSize: Theme.fontSize
            color: Theme.quickLookMuted
        }
    }

    Item {
        id: controls
        objectName: "controls"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        width: Math.min(parent.width, Theme.quickLookControlsWidth)
        height: root.volumeAbove ? 2 * Theme.quickLookControlsHeight + Theme.quickLookCaptionGap : Theme.quickLookControlsHeight
        visible: !root.failed
        opacity: !root.isVideo || root.awake || root.dragging ? 1 : 0

        Row {
            id: playing
            anchors.bottom: parent.bottom
            width: root.volumeAbove ? parent.width : parent.width - volumeRow.width - spacing
            height: Theme.quickLookControlsHeight
            spacing: Theme.quickLookCaptionGap

            Rectangle {
                id: playButton
                objectName: "play"
                width: Theme.toolbarButtonSize
                height: Theme.toolbarButtonSize
                anchors.verticalCenter: parent.verticalCenter
                radius: Theme.controlRadius
                color: playArea.containsMouse ? Theme.quickLookHoverBg : "transparent"
                Text {
                    anchors.centerIn: parent
                    text: player.playing ? Icons.pause : Icons.play
                    font.family: Icons.fontFamily
                    font.pixelSize: Theme.iconSize
                    color: Theme.quickLookText
                }
                MouseArea {
                    id: playArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: player.playing ? player.pause() : player.play()
                }
            }
            MediaSlider {
                id: seek
                objectName: "seek"
                width: playing.width - playButton.width - clock.width - 2 * playing.spacing
                enabled: player.seekable
                to: Math.max(1, player.duration)
                onMoved: player.position = value
                Binding on value { when: !seek.pressed; value: player.position; restoreMode: Binding.RestoreNone }
            }
            Text {
                id: clock
                anchors.verticalCenter: parent.verticalCenter
                text: PreviewController.clockText(player.position) + " / " + PreviewController.clockText(player.duration)
                font.pixelSize: Theme.smallFontSize
                color: Theme.quickLookMuted
            }
        }
        Row {
            id: volumeRow
            x: root.volumeAbove ? 0 : parent.width - width
            y: root.volumeAbove ? 0 : parent.height - height
            height: Theme.quickLookControlsHeight
            spacing: Theme.quickLookCaptionGap

            Text {
                id: speaker
                anchors.verticalCenter: parent.verticalCenter
                width: root.volumeAbove ? playButton.width : implicitWidth
                horizontalAlignment: Text.AlignHCenter
                text: Icons.volume
                font.family: Icons.fontFamily
                font.pixelSize: Theme.iconSize
                color: Theme.quickLookMuted
            }
            MediaSlider {
                id: loudness
                objectName: "loudness"
                width: root.volumeAbove ? seek.width : Theme.quickLookVolumeWidth
                onMoved: root.volumePicked(value)
                Binding on value { when: !loudness.pressed; value: root.volume; restoreMode: Binding.RestoreNone }
            }
        }
    }
}
