import QtQuick

Rectangle {
    id: root

    signal clicked()

    width: Theme.phoneRoundButtonSize
    height: Theme.phoneRoundButtonSize
    radius: Theme.phoneRowRadius
    color: area.pressed ? Qt.darker(Theme.accentFill, 1.2) : Theme.accentFill

    Text {
        anchors.centerIn: parent
        text: Icons.upload
        font.family: Icons.fontFamily
        font.pixelSize: Theme.phoneFileIconSize
        color: Theme.textOnAccent
    }
    MouseArea {
        id: area
        anchors.fill: parent
        onClicked: root.clicked()
    }
}
