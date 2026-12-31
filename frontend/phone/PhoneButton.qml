import QtQuick

// An icon to tap, as high as the bar it is in.
Rectangle {
    id: root

    property string icon: ""
    property bool dot: false          // something new is behind it
    signal clicked()

    width: Theme.phoneButtonHeight
    height: Theme.phoneButtonHeight
    radius: width / 2
    color: area.pressed ? Theme.pressedBg : "transparent"

    Text {
        anchors.centerIn: parent
        text: root.icon
        font.family: Icons.fontFamily
        font.pixelSize: Theme.phoneIconSize
        color: Theme.text
    }
    Rectangle {
        visible: root.dot
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.updateDotSize
        width: Theme.updateDotSize
        height: width
        radius: width / 2
        color: Theme.updateDot
    }
    MouseArea {
        id: area
        anchors.fill: parent
        onClicked: root.clicked()
    }
}
