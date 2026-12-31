import QtQuick

// The open tabs in a row that scrolls sideways, with the button for a new one at its end.
Item {
    id: root

    property alias count: list.count
    signal leaving()                         // another tab is about to be shown

    height: Theme.phoneTabHeight

    ListView {
        id: list
        anchors.left: parent.left
        anchors.right: add.left
        height: parent.height
        orientation: ListView.Horizontal
        spacing: Theme.toolbarMargin
        clip: true
        model: TabsController
        currentIndex: TabsController.currentIndex
        highlightMoveDuration: Theme.slideMs
        onCountChanged: Qt.callLater(() => list.positionViewAtIndex(TabsController.currentIndex, ListView.Contain))

        delegate: Rectangle {
            id: tab
            required property int index
            required property var session
            required property bool isCurrent

            width: Theme.phoneTabWidth
            height: Theme.phoneTabHeight
            radius: height / 2
            color: isCurrent ? Theme.selectionBg : Theme.fieldBg

            MouseArea {
                anchors.fill: parent
                onClicked: {
                    if (tab.isCurrent) return
                    root.leaving()
                    TabsController.selectTab(tab.index)
                }
            }
            Text {
                anchors.left: parent.left
                anchors.leftMargin: Theme.phonePadding
                anchors.right: closeButton.left
                anchors.verticalCenter: parent.verticalCenter
                text: tab.session?.title ?? ""
                textFormat: Text.PlainText
                elide: Text.ElideRight
                font.pixelSize: Theme.fontSize
                color: tab.isCurrent ? Theme.text : Theme.textMuted
            }
            Item {
                id: closeButton
                anchors.right: parent.right
                width: Theme.phoneTabClose
                height: parent.height
                Text {
                    anchors.centerIn: parent
                    text: Icons.close
                    font.family: Icons.fontFamily
                    font.pixelSize: Theme.phoneSmallFontSize
                    color: Theme.textMuted
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        if (tab.isCurrent) root.leaving()
                        TabsController.closeTab(tab.index)
                    }
                }
            }
        }
    }
    PhoneButton {
        id: add
        anchors.right: parent.right
        width: Theme.phoneTabHeight
        height: Theme.phoneTabHeight
        icon: Icons.add
        onClicked: { root.leaving(); TabsController.newTab() }
    }
}
