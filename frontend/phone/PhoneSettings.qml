import QtQuick

Rectangle {
    id: root

    signal closed()

    component Title: Text {
        topPadding: Theme.phonePadding
        font.pixelSize: Theme.phoneSmallFontSize
        color: Theme.accent
    }
    component Card: Rectangle {
        default property alias rows: rows.data
        width: parent.width
        height: rows.height
        radius: Theme.phoneRowRadius
        color: Theme.fieldBg
        Column {
            id: rows
            width: parent.width
        }
    }

    color: Theme.windowBg
    MouseArea { anchors.fill: parent }          // nothing below is meant

    PhoneButton {
        id: back
        icon: Icons.back
        x: 4
        y: 4
        onClicked: root.closed()
    }
    Text {
        id: heading
        anchors.top: back.bottom
        x: Theme.phonePadding + 4
        height: Theme.phoneBarHeight
        verticalAlignment: Text.AlignVCenter
        text: "Settings"
        font.pixelSize: Theme.phoneHeadingSize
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
            Rectangle {
                width: parent.width
                height: Theme.phoneButtonHeight
                radius: height / 2
                color: Theme.fieldBg
                Row {
                    id: themes
                    anchors.fill: parent
                    anchors.margins: 4
                    Repeater {
                        model: ["System", "Dark", "Light"]
                        delegate: Rectangle {
                            id: choice
                            required property int index
                            required property string modelData
                            readonly property bool chosen: SettingsController.themeMode === index
                            width: themes.width / 3
                            height: themes.height
                            radius: height / 2
                            color: chosen ? Theme.accentFill : "transparent"
                            Text {
                                anchors.centerIn: parent
                                text: choice.modelData
                                font.pixelSize: Theme.fontSize
                                color: choice.chosen ? Theme.textOnAccent : Theme.text
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: SettingsController.themeMode = choice.index
                            }
                        }
                    }
                }
            }
            Title { text: "Files" }
            Card {
                PhoneSwitchRow {
                    text: "Show hidden files"
                    checked: SettingsController.showHidden
                    onToggled: (checked) => SettingsController.showHidden = checked
                }
                PhoneSwitchRow {
                    text: "Show pictures of images, videos and PDFs"
                    checked: SettingsController.showThumbnails
                    onToggled: (checked) => SettingsController.showThumbnails = checked
                }
                PhoneSwitchRow {
                    text: "Show album art"
                    checked: SettingsController.showAlbumArt
                    onToggled: (checked) => SettingsController.showAlbumArt = checked
                }
            }
            Title { text: "Version " + UpdateController.version }
            Card {
                PhoneSwitchRow {
                    text: "Check for updates"
                    checked: UpdateController.autoCheck
                    onToggled: (checked) => UpdateController.autoCheck = checked
                }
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
