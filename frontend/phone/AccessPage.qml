import QtQuick

// Shown until Android lets the app see the files.
Rectangle {
    color: Theme.windowBg

    Column {
        anchors.centerIn: parent
        width: parent.width - 4 * Theme.phonePadding
        spacing: Theme.phonePadding
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: "ChaoticFiles needs access to all files to show and manage them. Turn it on in the next screen, then come back."
            font.pixelSize: Theme.phoneFontSize
            color: Theme.text
        }
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: label.implicitWidth + 4 * Theme.phonePadding
            height: Theme.phoneButtonHeight
            radius: Theme.controlRadius
            color: Theme.accentFill
            Text {
                id: label
                anchors.centerIn: parent
                text: "Allow access"
                font.pixelSize: Theme.phoneFontSize
                color: Theme.textOnAccent
            }
            MouseArea {
                anchors.fill: parent
                onClicked: StorageAccess.request()
            }
        }
    }
}
