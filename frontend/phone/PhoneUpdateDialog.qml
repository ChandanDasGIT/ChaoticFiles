import QtQuick
import QtQuick.Controls.Basic

// A new version: offers it and shows its download. Only draws PhoneUpdater.
DialogFrame {
    id: root

    width: Math.min(Theme.dialogWidth, maxWidth)
    closePolicy: PhoneUpdater.downloading ? Popup.CloseOnEscape : Popup.CloseOnEscape | Popup.CloseOnPressOutside
    onClosed: PhoneUpdater.cancel()
    Component.onCompleted: PhoneUpdater.start()

    Connections {
        target: PhoneUpdater
        function onWindowWanted() { root.open() }
        function onWindowDone() { root.close() }
    }

    Column {
        width: parent.width
        spacing: 14

        Text {
            width: parent.width
            text: PhoneUpdater.title
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            font.pixelSize: Theme.dialogTitleSize
            font.weight: Font.DemiBold
            color: Theme.text
        }
        Text {
            width: parent.width
            visible: text !== ""
            text: PhoneUpdater.text
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            font.pixelSize: Theme.fontSize
            color: Theme.textMuted
        }
        Flickable {
            width: parent.width
            height: Math.min(notes.implicitHeight, Theme.updateNotesHeight)
            visible: notes.text !== ""
            contentHeight: notes.implicitHeight
            clip: true
            ScrollBar.vertical: ThinScrollBar {}

            Text {
                id: notes
                width: parent.width
                text: PhoneUpdater.notes
                textFormat: Text.MarkdownText
                wrapMode: Text.Wrap
                font.pixelSize: Theme.smallFontSize
                color: Theme.text
                linkColor: Theme.accent
                onLinkActivated: (link) => Qt.openUrlExternally(link)
            }
        }
        Rectangle {
            width: parent.width
            height: Theme.progressHeight
            visible: PhoneUpdater.downloading
            radius: height / 2
            color: Theme.dialogFieldBg
            Rectangle {
                width: parent.width * PhoneUpdater.percent / 100
                height: parent.height
                radius: parent.radius
                color: Theme.accent
            }
        }
        Text {
            visible: PhoneUpdater.downloading
            text: PhoneUpdater.percent + "%"
            font.pixelSize: Theme.smallFontSize
            color: Theme.textMuted
        }
        Text {
            width: parent.width
            visible: text !== ""
            text: PhoneUpdater.error
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            font.pixelSize: Theme.fontSize
            color: Theme.danger
        }
        Row {
            anchors.right: parent.right
            spacing: 8
            DialogButton { text: PhoneUpdater.closeButton; onClicked: root.close() }
            DialogButton { visible: text !== ""; primary: true; text: PhoneUpdater.mainButton; onClicked: PhoneUpdater.mainAction() }
        }
        DialogButton {
            anchors.right: parent.right
            visible: PhoneUpdater.offersPage
            text: "Download it yourself"
            onClicked: PhoneUpdater.openPage()
        }
        DialogButton {
            anchors.right: parent.right
            visible: PhoneUpdater.offersSkip
            text: "Skip this version"
            onClicked: PhoneUpdater.skip()
        }
    }
}
