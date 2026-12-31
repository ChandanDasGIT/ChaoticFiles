import QtQuick

// Connect to a NAS or server. The password is only kept, in the keyring, if the server is to be remembered.
DialogFrame {
    id: root

    property string problem: ""
    property bool working: false

    function ask() {
        problem = ""
        working = false
        address.text = ""
        user.text = ""
        password.text = ""
        remember.checked = false
        open()
        address.forceActiveFocus()
    }

    function accept() {
        if (address.text === "" || working) return
        problem = ""
        working = true
        PlacesController.connectShare(address.text, user.text, password.text, remember.checked)
    }

    Connections {
        target: PlacesController
        function onConnectFinished(failure) {
            root.working = false
            root.problem = failure
            if (failure === "") root.close()
        }
    }

    component Field: Rectangle {
        id: field
        readonly property alias input: input
        property Item next
        property alias text: input.text
        property alias echoMode: input.echoMode
        property string hint: ""
        function forceActiveFocus() { input.forceActiveFocus() }

        width: parent.width
        height: Theme.dialogFieldHeight
        z: input.activeFocus ? 1 : 0           // over the next one, for the part of handleArea that is there
        radius: Theme.controlRadius
        color: Theme.dialogFieldBg
        border.color: input.activeFocus ? Theme.accent : Theme.menuBorder

        TextInput {
            id: input
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            verticalAlignment: TextInput.AlignVCenter
            clip: true
            selectByMouse: true
            inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
            font.pixelSize: Theme.fontSize
            color: Theme.text
            selectionColor: Theme.selectionBg
            selectedTextColor: Theme.text
            KeyNavigation.tab: field.next          // Shift+Tab goes back by itself
            Keys.onReturnPressed: root.accept()
            Keys.onEnterPressed: root.accept()
        }
        Text {
            anchors.left: parent.left
            anchors.leftMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            anchors.right: parent.right
            anchors.rightMargin: 10
            visible: input.text === "" && input.preeditText === ""
            elide: Text.ElideRight
            text: field.hint
            font.pixelSize: Theme.fontSize
            color: Theme.textDim
        }
        // A finger that misses the cursor's handle, which hangs below the box, moves the cursor all the same.
        // A tap there is meant for the next box.
        MouseArea {
            id: handleArea
            property real grab: 0
            property real pressedAt: 0
            property bool moving: false
            property int fixed: -1                  // the other end of what is selected

            visible: Theme.phone && input.activeFocus && input.text !== ""
            anchors.top: parent.bottom
            width: parent.width
            height: Theme.phoneHandleReach
            preventStealing: true
            onPressed: (mouse) => {
                const x = mapToItem(input, mouse.x, 0).x
                const start = input.positionToRectangle(input.selectionStart).x
                const end = input.positionToRectangle(input.selectionEnd).x
                const nearStart = Math.abs(x - start) < Math.abs(x - end)
                fixed = input.selectedText === "" ? -1 : nearStart ? input.selectionEnd : input.selectionStart
                grab = x - (nearStart ? start : end)
                pressedAt = x
                moving = false
            }
            onPositionChanged: (mouse) => {
                const x = mapToItem(input, mouse.x, 0).x
                if (!moving && Math.abs(x - pressedAt) < Application.styleHints.startDragDistance) return
                moving = true
                const place = input.positionAt(x - grab, input.height / 2)
                if (fixed < 0) input.cursorPosition = place
                else if (place !== fixed) input.select(fixed, place)
            }
            onReleased: if (!moving && field.next) field.next.forceActiveFocus()
        }
    }

    width: Math.min(Theme.dialogWidth, maxWidth)

    FontMetrics {
        id: problemMetrics
        font.pixelSize: Theme.smallFontSize
    }

    Column {
        width: parent.width
        spacing: 10

        Text {
            text: "Connect to Server"
            font.pixelSize: Theme.dialogTitleSize
            font.weight: Font.DemiBold
            color: Theme.text
        }
        Column {
            width: parent.width
            spacing: Theme.dialogFieldGap
            Field { id: address; hint: PlacesController.exampleAddress; next: user.input }
            Field { id: user; hint: "User name (optional)"; next: password.input }
            Field { id: password; hint: "Password (optional)"; echoMode: TextInput.Password; next: remember }
        }
        CheckRow {
            id: remember
            text: "Remember this server"
            KeyNavigation.tab: address.input
            Keys.onSpacePressed: checked = !checked
            Keys.onReturnPressed: root.accept()
            Keys.onEnterPressed: root.accept()
        }
        Text {
            width: parent.width
            height: Math.ceil(maximumLineCount * problemMetrics.lineSpacing)     // always there: a dialog can't count on growing once open
            text: root.problem
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            maximumLineCount: Theme.dialogProblemLines
            elide: Text.ElideRight
            font.pixelSize: Theme.smallFontSize
            color: Theme.danger
        }
        Row {
            anchors.right: parent.right
            spacing: 8
            DialogButton { text: "Cancel"; onClicked: root.close() }
            DialogButton { text: root.working ? "Connecting…" : "Connect"; primary: true; active: !root.working; onClicked: root.accept() }
        }
    }
}
