import QtQuick

Rectangle {
    id: root

    property string name: ""
    property string icon: ""
    property color iconColor: active ? Theme.accent : Theme.textMuted
    property bool active: false
    property bool dimmed: false
    property bool dot: false
    signal clicked()
    signal held(real sceneX, real sceneY)

    width: parent ? parent.width : 0
    height: Theme.phonePlaceHeight
    color: "transparent"

    Rectangle {
        anchors.fill: parent
        anchors.leftMargin: Theme.phoneRowMargin
        anchors.rightMargin: Theme.phoneRowMargin
        radius: height / 2
        color: root.active ? Theme.selectionBg : area.pressed ? Theme.pressedBg : "transparent"
    }

    Text {
        id: glyph
        anchors.left: parent.left
        anchors.leftMargin: Theme.phonePadding + Theme.phoneRowMargin
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.phoneIconWidth
        text: root.icon
        font.family: Icons.fontFamily
        font.pixelSize: Theme.phoneIconSize
        color: root.iconColor
    }
    Text {
        anchors.left: glyph.right
        anchors.right: parent.right
        anchors.rightMargin: Theme.phonePadding
        anchors.verticalCenter: parent.verticalCenter
        text: root.name
        textFormat: Text.PlainText
        elide: Text.ElideMiddle
        font.pixelSize: Theme.phoneFontSize
        color: root.dimmed ? Theme.textMuted : Theme.text
    }
    Rectangle {
        visible: root.dot
        anchors.right: parent.right
        anchors.rightMargin: Theme.phonePadding
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.updateDotSize
        height: width
        radius: width / 2
        color: Theme.updateDot
    }
    MouseArea {
        id: area
        anchors.fill: parent
        onClicked: root.clicked()
        onPressAndHold: (mouse) => {
            const place = mapToItem(null, mouse.x, mouse.y)
            root.held(place.x, place.y)
        }
    }
}
