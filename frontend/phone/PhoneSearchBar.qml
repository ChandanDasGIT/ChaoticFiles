import QtQuick

// Typing narrows the folder at once. The two buttons look in the folders below it, or inside its files.
Rectangle {
    id: root

    property var session
    property bool open: false
    property bool recursive: false
    property bool insideFiles: false
    readonly property bool walking: recursive || insideFiles        // slow, so it waits for a pause in typing
    signal finished()

    function start() {
        open = true
        type()
    }

    function type() {
        input.readOnly = false
        input.forceActiveFocus()
        Qt.inputMethod.show()
    }
    function putKeyboardAway() {
        input.readOnly = true               // or the keyboard is back as soon as the field has the focus again
        Qt.inputMethod.hide()
    }

    function stop() {
        if (!open) return
        open = false
        delay.stop()
        input.text = ""
        session.endSearch()
        finished()
    }

    function apply() {
        if (input.text === "") session.endSearch()
        else if (walking) session.search(input.text, insideFiles)
        else session.setFilter(input.text)
    }

    function choose(below, inside) {
        recursive = below
        insideFiles = inside
        session.endSearch()
        apply()
    }

    Connections {
        target: root.session
        function onLocationChanged() {
            root.stop()
            if (!root.session.canSearchInside) root.insideFiles = false
        }
    }

    height: open ? column.height + 2 * Theme.toolbarMargin : 0
    visible: open
    color: Theme.toolbarBg

    Timer {
        id: delay
        interval: Theme.searchDelayMs
        onTriggered: root.apply()
    }

    Column {
        id: column
        x: Theme.phonePadding
        y: Theme.toolbarMargin
        width: parent.width - 2 * Theme.phonePadding
        spacing: Theme.toolbarMargin

        Rectangle {
            width: parent.width
            height: Theme.phoneButtonHeight
            radius: height / 2
            color: Theme.fieldBg
            PhoneButton {
                id: leave
                icon: Icons.back
                onClicked: root.stop()
            }
            Text {
                anchors.left: leave.right
                anchors.verticalCenter: parent.verticalCenter
                visible: input.text === "" && input.preeditText === ""
                text: "Search files"
                font.pixelSize: Theme.phoneFontSize
                color: Theme.textMuted
            }
            TextInput {
                id: input
                anchors.fill: parent
                anchors.leftMargin: leave.width
                anchors.rightMargin: Theme.phonePadding
                verticalAlignment: TextInput.AlignVCenter
                clip: true
                inputMethodHints: Qt.ImhNoPredictiveText
                font.pixelSize: Theme.phoneFontSize
                color: Theme.text
                selectionColor: Theme.selectionBg
                selectedTextColor: Theme.text
                TapHandler { onTapped: if (input.readOnly) root.type() }
                onTextChanged: if (root.open) root.walking ? delay.restart() : root.apply()
                Keys.onReturnPressed: Qt.inputMethod.hide()
                Keys.onEnterPressed: Qt.inputMethod.hide()
            }
        }
        Row {
            spacing: Theme.toolbarMargin
            DialogButton { text: "All Subfolders"; primary: root.recursive; onClicked: root.choose(!root.recursive, false) }
            DialogButton { visible: root.session?.canSearchInside ?? false; text: "Inside Files"; primary: root.insideFiles; onClicked: root.choose(false, !root.insideFiles) }
        }
    }
}
