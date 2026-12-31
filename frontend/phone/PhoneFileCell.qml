import QtQuick

// One file or folder in the phone's grid: its picture or icon over its name.
Item {
    id: root

    required property int index
    required property string name
    required property string modifiedText
    required property string category
    required property string path
    required property bool isHidden
    required property bool isBroken
    required property bool isSelected
    required property bool isCut
    required property string iconKey
    required property string colorKey

    property int imageSize
    property bool selecting: false

    signal tapped()
    signal held(real sceneX, real sceneY)

    readonly property bool hasPicture: category === "audio" ? SettingsController.showAlbumArt
                                     : SettingsController.showThumbnails && ["image", "video", "pdf"].includes(category)
    readonly property bool marked: selecting && isSelected
    readonly property color tint: isBroken ? Theme.danger : Theme.itemColor(category, colorKey)

    width: GridView.view.cellWidth
    height: GridView.view.cellHeight
    opacity: isCut ? Theme.cutOpacity : 1

    Rectangle {
        anchors.fill: parent
        anchors.margins: 2
        radius: Theme.phoneRowRadius
        color: root.marked ? Theme.selectionBg : area.pressed ? Theme.pressedBg : "transparent"
    }
    Rectangle {
        id: tile
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: Theme.gridPadding
        width: root.imageSize
        height: root.imageSize
        radius: width * Theme.phoneTileRadius / Theme.phoneTileSize
        color: picture.visible ? "transparent" : Qt.alpha(root.tint, Theme.phoneTileTint)
        opacity: root.isHidden ? Theme.hiddenOpacity : 1

        Text {
            anchors.centerIn: parent
            visible: !picture.visible
            text: root.isBroken ? Icons.warning : Icons.forItem(root.category, root.iconKey)
            font.family: Icons.fontFamily
            font.pixelSize: root.imageSize * Theme.phoneFileIconSize / Theme.phoneTileSize
            color: root.tint
        }
        Image {
            id: picture
            anchors.fill: parent
            visible: status === Image.Ready && implicitWidth > 0     // an empty one also has a paintedWidth
            asynchronous: true
            sourceSize.width: width * Screen.devicePixelRatio
            sourceSize.height: height * Screen.devicePixelRatio
            source: root.hasPicture ? "image://thumb/tile-" + root.category + "/" + encodeURIComponent(root.path) + "#" + root.modifiedText : ""
        }
        Rectangle {
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 4
            visible: root.marked
            width: Theme.checkBoxSize
            height: width
            radius: width / 2
            color: Theme.accent
            Text {
                anchors.centerIn: parent
                text: Icons.check
                font.family: Icons.fontFamily
                font.pixelSize: Theme.phoneSmallFontSize
                color: Theme.selectionBg
            }
        }
    }
    Text {
        anchors.top: tile.bottom
        anchors.topMargin: 4
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 6
        horizontalAlignment: Text.AlignHCenter
        text: root.name
        textFormat: Text.PlainText
        wrapMode: Text.WrapAtWordBoundaryOrAnywhere
        maximumLineCount: 2
        elide: Text.ElideRight
        font.pixelSize: Theme.phoneSmallFontSize
        color: root.isBroken ? Theme.danger : Theme.text
        opacity: root.isHidden ? Theme.hiddenOpacity : 1
    }
    MouseArea {
        id: area
        anchors.fill: parent
        onClicked: root.tapped()
        onPressAndHold: (mouse) => {
            const place = mapToItem(null, mouse.x, mouse.y)
            root.held(place.x, place.y)
        }
    }
}
