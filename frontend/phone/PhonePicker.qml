import QtQuick

// Over the whole screen while an upload is prepared: ticks what goes to the server, or finds the folder there.
Rectangle {
    id: root

    signal connectRequested()
    readonly property var session: Uploader.session

    color: Theme.windowBg

    MouseArea { anchors.fill: parent }          // nothing below is meant

    Rectangle {
        id: bar
        width: parent.width
        height: Theme.phoneBarHeight
        color: Theme.toolbarBg
        PhoneButton {
            id: leave
            anchors.verticalCenter: parent.verticalCenter
            icon: Icons.close
            onClicked: Uploader.close()
        }
        Column {
            anchors.left: leave.right
            anchors.right: up.left
            anchors.verticalCenter: parent.verticalCenter
            Text {
                width: parent.width
                text: Uploader.browsing ? root.session.title : "Upload to…"
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                font.pixelSize: Theme.phoneTitleSize
                font.weight: Font.DemiBold
                color: Theme.text
            }
            Text {
                width: parent.width
                text: Uploader.hint
                elide: Text.ElideRight
                font.pixelSize: Theme.phoneSmallFontSize
                color: Theme.textMuted
            }
        }
        PhoneButton {
            id: up
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            visible: Uploader.browsing && root.session.canGoUp
            icon: Icons.up
            onClicked: root.session.goUp()
        }
    }
    Loader {
        anchors.top: bar.bottom
        anchors.bottom: actions.top
        width: parent.width
        active: Uploader.browsing
        sourceComponent: PhoneFileList {
            session: root.session
            ticking: !Uploader.choosesPlace
            foldersOnly: Uploader.choosesPlace
            onOpened: (row) => Uploader.tap(row)
            onTicked: (row) => Uploader.tick(row)
        }
    }
    Column {
        anchors.top: bar.bottom
        width: parent.width
        visible: !Uploader.browsing
        Repeater {
            model: PlacesController.shares
            delegate: PhoneSidebarRow {
                required property var modelData
                name: modelData.name
                icon: Icons.network
                dimmed: modelData.path === ""
                onClicked: modelData.path !== "" ? Uploader.takeServer(modelData.path) : PlacesController.connectSavedShare(modelData.address)
            }
        }
        PhoneSidebarRow {
            name: "Connect to Server…"
            icon: Icons.network
            onClicked: root.connectRequested()
        }
    }
    ProgressLine {
        anchors.top: bar.bottom
        width: parent.width
        loading: Uploader.browsing && root.session.loading
    }
    Rectangle {
        id: actions
        anchors.bottom: parent.bottom
        width: parent.width
        height: Theme.phoneBarHeight
        color: Theme.toolbarBg
        Text {
            anchors.left: parent.left
            anchors.leftMargin: Theme.phonePadding
            anchors.right: go.left
            anchors.rightMargin: Theme.phonePadding
            anchors.verticalCenter: parent.verticalCenter
            text: Uploader.summary
            elide: Text.ElideRight
            font.pixelSize: Theme.phoneFontSize
            color: Theme.textMuted
        }
        DialogButton {
            id: go
            anchors.right: parent.right
            anchors.rightMargin: Theme.phonePadding
            anchors.verticalCenter: parent.verticalCenter
            text: Uploader.startText
            primary: true
            active: Uploader.ready
            onClicked: Uploader.start()
        }
    }
}
