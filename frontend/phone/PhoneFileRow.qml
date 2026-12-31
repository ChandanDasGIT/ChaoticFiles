import QtQuick

Rectangle {
    id: root

    required property int index
    required property string name
    required property string sizeText
    required property string modifiedText
    required property string category
    required property bool isDirectory
    required property bool isHidden
    required property bool isBroken
    required property string iconKey
    required property string colorKey

    required property string path
    required property string typeText
    required property bool isSelected
    required property bool isCut
    property bool selecting: false
    property bool ticking: false             // with a box to tick at the end
    property bool faded: false
    property bool showsPlace: false          // where it is, in place of its details

    signal tapped()
    signal ticked()
    signal held(real sceneX, real sceneY)

    readonly property bool hasPicture: category === "audio" ? SettingsController.showAlbumArt
                                     : SettingsController.showThumbnails && ["image", "video", "pdf"].includes(category)

    width: ListView.view.width
    height: Theme.phoneRowHeight
    readonly property bool marked: (selecting || ticking) && isSelected
    readonly property color tint: isBroken ? Theme.danger : Theme.itemColor(category, colorKey)

    color: "transparent"
    opacity: isCut || faded ? Theme.cutOpacity : 1

    Rectangle {
        anchors.fill: parent
        anchors.leftMargin: Theme.phoneRowMargin
        anchors.rightMargin: Theme.phoneRowMargin
        anchors.topMargin: 2
        anchors.bottomMargin: 2
        radius: Theme.phoneRowRadius
        color: root.marked ? Theme.selectionBg : area.pressed ? Theme.pressedBg : "transparent"
    }
    Rectangle {
        id: icon
        anchors.left: parent.left
        anchors.leftMargin: Theme.phonePadding
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.phoneTileSize
        height: Theme.phoneTileSize
        radius: Theme.phoneTileRadius
        color: picture.visible ? "transparent" : Qt.alpha(root.marked ? Theme.accent : root.tint, Theme.phoneTileTint)
        opacity: root.isHidden ? Theme.hiddenOpacity : 1

        Text {
            anchors.centerIn: parent
            visible: !picture.visible && !root.marked
            text: root.isBroken ? Icons.warning : Icons.forItem(root.category, root.iconKey)
            font.family: Icons.fontFamily
            font.pixelSize: Theme.phoneFileIconSize
            color: root.tint
        }
        Rectangle {
            anchors.centerIn: parent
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
        Image {
            id: picture
            anchors.fill: parent
            visible: status === Image.Ready && implicitWidth > 0 && !root.marked     // an empty one also has a paintedWidth
            asynchronous: true
            sourceSize.width: width * Screen.devicePixelRatio
            sourceSize.height: height * Screen.devicePixelRatio
            source: root.hasPicture ? "image://thumb/tile-" + root.category + "/" + encodeURIComponent(root.path) + "#" + root.modifiedText : ""
        }
    }
    Column {
        anchors.left: icon.right
        anchors.leftMargin: Theme.phonePadding - 2
        anchors.right: parent.right
        anchors.rightMargin: root.ticking ? Theme.phoneBarHeight : Theme.phonePadding
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        Text {
            width: parent.width
            text: root.name
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
            font.pixelSize: Theme.phoneFontSize
            color: root.isBroken ? Theme.danger : Theme.text
            opacity: root.isHidden ? Theme.hiddenOpacity : 1
        }
        Text {
            width: parent.width
            text: root.showsPlace ? root.typeText : [root.modifiedText, root.sizeText || (root.isDirectory ? "" : root.typeText)].filter((part) => part).join("   ·   ")
            textFormat: Text.PlainText
            elide: root.showsPlace ? Text.ElideMiddle : Text.ElideRight
            font.pixelSize: Theme.phoneSmallFontSize
            color: Theme.textMuted
        }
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
    MouseArea {
        anchors.right: parent.right
        width: Theme.phoneBarHeight
        height: parent.height
        visible: root.ticking
        onClicked: root.ticked()
        Rectangle {
            anchors.centerIn: parent
            width: Theme.checkBoxSize
            height: Theme.checkBoxSize
            radius: width / 2
            color: root.isSelected ? Theme.accentFill : "transparent"
            border.color: root.isSelected ? Theme.accentFill : Theme.textMuted
            Text {
                anchors.centerIn: parent
                visible: root.isSelected
                text: Icons.check
                font.family: Icons.fontFamily
                font.pixelSize: Theme.phoneSmallFontSize
                color: Theme.textOnAccent
            }
        }
    }
}
