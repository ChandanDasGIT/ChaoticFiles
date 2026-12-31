import QtQuick

Item {
    id: root

    property string text: ""
    property bool checked: false
    signal toggled(bool checked)

    width: parent ? parent.width : 0
    height: Theme.phoneBarHeight

    Text {
        anchors.left: parent.left
        anchors.leftMargin: Theme.phonePadding
        anchors.right: track.left
        anchors.rightMargin: Theme.phonePadding
        anchors.verticalCenter: parent.verticalCenter
        text: root.text
        wrapMode: Text.Wrap
        font.pixelSize: Theme.phoneFontSize
        color: Theme.text
    }
    Rectangle {
        id: track
        readonly property int gap: 3
        anchors.right: parent.right
        anchors.rightMargin: Theme.phonePadding
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.phoneSwitchWidth
        height: Theme.phoneSwitchHeight
        radius: height / 2
        color: root.checked ? Theme.accent : Theme.phoneSwitchOff
        Rectangle {
            x: root.checked ? parent.width - width - track.gap : track.gap
            y: track.gap
            width: parent.height - 2 * track.gap
            height: width
            radius: width / 2
            color: root.checked ? Theme.phoneSwitchKnob : "#ffffff"
            Behavior on x { NumberAnimation { duration: Theme.slideMs / 2 } }
        }
    }
    MouseArea {
        anchors.fill: parent
        onClicked: root.toggled(!root.checked)
    }
}
