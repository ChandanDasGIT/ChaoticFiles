import QtQuick
import QtMultimedia

// A video or a song in quick look, playing at once. The controls of a video hide while the mouse rests.
// QuickLook loads this by its file name, so Qt Multimedia is only loaded when something is played.
Item {
    id: root

    property string path: ""
    property bool isVideo: false
    property real volume: 1
    signal volumePicked(real volume)

    readonly property bool failed: player.error !== MediaPlayer.NoError
    property bool awake: true

    MediaPlayer {
        id: player
        source: root.path === "" ? "" : PreviewController.fileUrl(root.path)
        videoOutput: video
        audioOutput: AudioOutput { volume: root.volume }
        onSourceChanged: if (root.path !== "") play()
    }

    HoverHandler {
        margin: Theme.quickLookMargin
        onPointChanged: { root.awake = true; idle.restart() }
    }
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

    Row {
        id: controls
        objectName: "controls"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        width: Math.min(parent.width, Theme.quickLookControlsWidth)
        height: Theme.quickLookControlsHeight
        spacing: Theme.quickLookCaptionGap
        visible: !root.failed
        opacity: !root.isVideo || root.awake || seek.pressed || loudness.pressed ? 1 : 0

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
            width: controls.width - playButton.width - clock.width - speaker.width - loudness.width - 4 * controls.spacing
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
        Text {
            id: speaker
            anchors.verticalCenter: parent.verticalCenter
            text: Icons.volume
            font.family: Icons.fontFamily
            font.pixelSize: Theme.iconSize
            color: Theme.quickLookMuted
        }
        MediaSlider {
            id: loudness
            objectName: "loudness"
            width: Theme.quickLookVolumeWidth
            onMoved: root.volumePicked(value)
            Binding on value { when: !loudness.pressed; value: root.volume; restoreMode: Binding.RestoreNone }
        }
    }
}
