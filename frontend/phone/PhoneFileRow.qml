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
    color: (selecting || ticking) && isSelected ? Theme.selectionBg : area.pressed ? Theme.pressedBg : "transparent"
    opacity: isCut || faded ? Theme.cutOpacity : 1

    Text {
        id: icon
        anchors.left: parent.left
        anchors.leftMargin: Theme.phonePadding
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.phoneIconWidth
        text: root.isBroken ? Icons.warning : Icons.forItem(root.category, root.iconKey)
        font.family: Icons.fontFamily
        font.pixelSize: Theme.phoneFileIconSize
        color: root.isBroken ? Theme.danger : Theme.itemColor(root.category, root.colorKey)
        opacity: picture.shown ? 0 : root.isHidden ? Theme.hiddenOpacity : 1
    }
    Image {
        id: picture
        readonly property bool shown: status === Image.Ready && paintedWidth > 0
        x: icon.x - (Theme.phonePictureSize - Theme.phoneFileIconSize) / 2
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.phonePictureSize
        height: Theme.phonePictureSize
        visible: shown
        asynchronous: true
        fillMode: Image.PreserveAspectFit
        sourceSize.width: width * Screen.devicePixelRatio
        sourceSize.height: height * Screen.devicePixelRatio
        opacity: root.isHidden ? Theme.hiddenOpacity : 1
        source: root.hasPicture ? "image://thumb/" + root.category + "/" + encodeURIComponent(root.path) + "#" + root.modifiedText : ""
    }
    Column {
        anchors.left: icon.right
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
            radius: 3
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
