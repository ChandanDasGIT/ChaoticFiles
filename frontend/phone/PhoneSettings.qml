import QtQuick

Rectangle {
    id: root

    signal closed()

    component Title: Text {
        topPadding: Theme.phonePadding
        font.pixelSize: Theme.phoneSmallFontSize
        color: Theme.accent
    }
    component Toggle: Item {
        property alias text: row.text
        property alias checked: row.checked
        width: parent.width
        height: Theme.phoneButtonHeight
        CheckRow {
            id: row
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    color: Theme.windowBg
    MouseArea { anchors.fill: parent }          // nothing below is meant

    PhoneButton {
        id: back
        icon: Icons.back
        anchors.verticalCenter: heading.verticalCenter
        onClicked: root.closed()
    }
    Text {
        id: heading
        anchors.left: back.right
        height: Theme.phoneBarHeight
        verticalAlignment: Text.AlignVCenter
        text: "Settings"
        font.pixelSize: Theme.phoneTitleSize
        font.weight: Font.DemiBold
        color: Theme.text
    }
    Flickable {
        anchors.top: heading.bottom
        anchors.bottom: parent.bottom
        x: Theme.phonePadding
        width: parent.width - 2 * Theme.phonePadding
        contentHeight: column.height
        clip: true

        Column {
            id: column
            width: parent.width
            spacing: Theme.toolbarMargin

            Title { text: "Theme" }
            Row {
                spacing: Theme.toolbarMargin
                Repeater {
                    model: ["System", "Dark", "Light"]
                    delegate: DialogButton {
                        required property int index
                        required property string modelData
                        text: modelData
                        primary: SettingsController.themeMode === index
                        onClicked: SettingsController.themeMode = index
                    }
                }
            }
            Title { text: "Files" }
            Toggle {
                text: "Show hidden files"
                checked: SettingsController.showHidden
                onCheckedChanged: SettingsController.showHidden = checked
            }
            Toggle {
                text: "Show pictures of images, videos and PDFs"
                checked: SettingsController.showThumbnails
                onCheckedChanged: SettingsController.showThumbnails = checked
            }
            Toggle {
                text: "Show album art"
                checked: SettingsController.showAlbumArt
                onCheckedChanged: SettingsController.showAlbumArt = checked
            }
            Title { text: "Version " + UpdateController.version }
            Toggle {
                text: "Check for updates"
                checked: UpdateController.autoCheck
                onCheckedChanged: UpdateController.autoCheck = checked
            }
            Text {
                width: parent.width
                visible: text !== ""
                wrapMode: Text.Wrap
                text: UpdateController.available ? "Version " + UpdateController.latestVersion + " is available." : UpdateController.status
                font.pixelSize: Theme.phoneFontSize
                color: Theme.textMuted
            }
            Row {
                spacing: Theme.toolbarMargin
                DialogButton { text: "Check now"; active: !UpdateController.busy; onClicked: UpdateController.checkNow() }
                DialogButton {
                    visible: UpdateController.available
                    primary: true
                    text: "Open download page"
                    onClicked: UpdateController.openReleasePage()
                }
            }
        }
    }
}
