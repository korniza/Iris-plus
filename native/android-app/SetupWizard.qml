import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The first start's four questions (docs/files.md), as the desktop's
// gui/setup_wizard.cpp asks them: language, callsign, radio, and a test.
Pane {
    id: wizard
    required property var setup  // PhoneSetup
    required property var rig    // RigSettings: the permission to use the interface
    property int step: 0         // 1 to 4; 0: closed
    property bool alone: false   // opened at its test, to do only that
    signal startModem()          // asks for the microphone, if it has to; running already: nothing
    signal finished()
    readonly property int pixels: ApplicationWindow.window ? ApplicationWindow.window.simplePixels : 18

    visible: step > 0
    padding: 0
    font.pixelSize: pixels
    background: Rectangle { color: Colors.bg }

    function open(at) {
        alone = at === 4
        step = at
    }
    function back() {  // Android's Back
        if (step === 0) return false
        if (alone) close()
        else if (step > 1) step -= 1
        else return false
        return true
    }
    function close() {
        step = 0
        setup.testing = false
        finished()
    }
    onStepChanged: {
        if (step !== 4) setup.testing = false
        if (step === 3) {
            chosen = setup.radio
            flat = setup.flat
            socketMic.checked = !flat  // a click took the place of their bindings
            socketFlat.checked = flat
            setup.lookForCable()
        }
        if (step === 4) beginTest()
    }

    property string chosen: ""
    property bool flat: false
    readonly property var kind: {
        for (const r of setup.radios) if (r.id === chosen) return r
        return setup.radios[0]
    }

    // The interface first needs Android's permission, which it asks the operator for; then the modem can open it.
    property bool waiting: false
    function beginTest() {
        if (setup.cable.found === undefined || !setup.cable.found) setup.lookForCable()
        light = ""
        setup.testing = true
        rig.refreshDevices()
        if (rig.keying !== "vox" && rig.connection === "usb" && rig.device !== "" && !rig.devicePermitted) {
            waiting = true
            rig.requestPermission()
        }
        startModem()
    }
    Connections {
        target: wizard.rig
        function onDevicesChanged() {
            if (!wizard.waiting || !wizard.rig.devicePermitted) return
            wizard.waiting = false
            wizard.setup.setRadio(wizard.setup.radio, wizard.setup.flat)  // and the modem starts again, with the interface
            wizard.startModem()
        }
    }
    property string light: ""  // what the operator said: "yes", "no"
    readonly property string tx: setup.test.tx !== undefined ? setup.test.tx : ""
    readonly property var sound: setup.test.sound

    component Words: Label { Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText }
    component Dim: Words { color: Colors.dim }
    component Wide: PlainButton {
        Layout.fillWidth: true
        implicitHeight: Math.max(60, implicitContentHeight + topPadding + bottomPadding)
    }
    // A thing tested: its mark, its words, a line about it.
    component Line: Rectangle {
        id: line
        property string text: ""
        property string note: ""
        property string mark: ""  // "ok", "bad", or not known yet
        default property alias more: lineMore.data
        Layout.fillWidth: true
        implicitHeight: lineColumn.implicitHeight + 24
        radius: 12
        color: Colors.panel
        border.color: Colors.line
        ColumnLayout {
            id: lineColumn
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 12; leftMargin: 16; rightMargin: 16 }
            spacing: 4
            RowLayout {
                spacing: 10
                Label {
                    text: line.mark === "ok" ? "\u2713" : line.mark === "bad" ? "!" : "?"
                    color: line.mark === "ok" ? Colors.good : line.mark === "bad" ? Colors.error : Colors.dim
                    font.bold: true
                    Layout.alignment: Qt.AlignTop
                    Layout.minimumWidth: 20
                    Accessible.ignored: true  // the note says it in words
                }
                ColumnLayout {
                    spacing: 0
                    Words { text: line.text; font.bold: true }
                    Dim { text: line.note; visible: text !== "" }
                }
            }
            RowLayout { id: lineMore; spacing: 12 }
        }
    }

    // ---- 1: language
    Step {
        objectName: "language"
        anchors.fill: parent
        visible: wizard.step === 1
        above: qsTr("Step %1 of 4").arg(1)
        title: qsTr("Choose your language")
        ButtonGroup { id: languages }
        Repeater {
            model: wizard.setup.languages
            Option {
                required property var modelData
                objectName: "language_" + modelData.code
                text: modelData.name
                about: modelData.english
                ButtonGroup.group: languages
                checked: wizard.setup.language === modelData.code
                onClicked: wizard.setup.language = modelData.code
            }
        }
        Dim { text: qsTr("You can change it later in Settings.") }
        foot: Wide { objectName: "next_1"; highlighted: true; text: qsTr("Next"); onClicked: wizard.step = 2 }
    }

    // ---- 2: callsign
    Step {
        id: station
        objectName: "callsign"
        anchors.fill: parent
        visible: wizard.step === 2
        above: qsTr("Step %1 of 4").arg(2)
        title: qsTr("What is your callsign?")
        property string wrong: ""
        onVisibleChanged: if (visible) {
            call.text = wizard.setup.call
            name.text = wizard.setup.name
            wrong = ""
            call.forceActiveFocus()
        }
        function next() {
            wrong = wizard.setup.setCall(call.text, name.text)
            if (wrong === "") { Qt.inputMethod.hide(); wizard.step = 3 }
        }
        Words { id: callLabel; text: qsTr("Callsign") }
        TextField {
            id: call
            objectName: "setup_call"
            Layout.fillWidth: true
            font.pixelSize: Math.round(wizard.pixels * 1.25)
            font.bold: true
            font.capitalization: Font.AllUppercase
            Accessible.name: callLabel.text
            inputMethodHints: Qt.ImhUppercaseOnly | Qt.ImhNoPredictiveText
            onTextEdited: station.wrong = ""
            onAccepted: station.next()
        }
        Words { objectName: "setup_error"; text: station.wrong; visible: text !== ""; color: Colors.error }
        Words { id: nameLabel; text: qsTr("Your name (optional)") }
        TextField {
            id: name
            objectName: "setup_name"
            Layout.fillWidth: true
            font.pixelSize: Math.round(wizard.pixels * 1.25)
            Accessible.name: nameLabel.text
            onAccepted: station.next()
        }
        Dim { text: qsTr("Your callsign is sent on the air with every contact.") }
        foot: [
            Wide { text: qsTr("Back"); onClicked: wizard.back() },
            Wide { objectName: "next_2"; highlighted: true; text: qsTr("Next"); onClicked: station.next() }
        ]
    }

    // ---- 3: radio
    Step {
        objectName: "radio"
        anchors.fill: parent
        visible: wizard.step === 3
        above: qsTr("Step %1 of 4").arg(3)
        title: qsTr("Which radio do you have?")
        ButtonGroup { id: radios }
        Repeater {
            model: wizard.setup.radios
            Option {
                required property var modelData
                objectName: "radio_" + modelData.id
                text: modelData.name
                about: modelData.note
                ButtonGroup.group: radios
                checked: wizard.kind.id === modelData.id
                onClicked: wizard.chosen = modelData.id
            }
        }
        Words { visible: wizard.kind.sockets; text: qsTr("Where is the cable plugged into the radio?") }
        ButtonGroup { id: sockets }
        Option {
            id: socketMic
            objectName: "socket_mic"
            visible: wizard.kind.sockets
            text: qsTr("Microphone socket")
            ButtonGroup.group: sockets
            checked: !wizard.flat
            onClicked: wizard.flat = false
        }
        Option {
            id: socketFlat
            objectName: "socket_flat"
            visible: wizard.kind.sockets
            text: qsTr("9600 or data port")
            ButtonGroup.group: sockets
            checked: wizard.flat
            onClicked: wizard.flat = true
        }
        Line {
            objectName: "cable"
            mark: wizard.setup.cable.found ? "ok" : ""
            text: wizard.setup.cable.text
            note: wizard.setup.cable.note
            Wide { text: qsTr("Look again"); onClicked: wizard.setup.lookForCable() }
        }
        foot: [
            Wide { text: qsTr("Back"); onClicked: wizard.back() },
            Wide {
                objectName: "next_3"
                highlighted: true
                text: qsTr("Next")
                onClicked: {
                    wizard.setup.setRadio(wizard.kind.id, wizard.kind.sockets && wizard.flat)
                    wizard.step = 4
                }
            }
        ]
    }

    // ---- 4: test
    Step {
        objectName: "test"
        anchors.fill: parent
        visible: wizard.step === 4
        above: wizard.alone ? "" : qsTr("Step %1 of 4").arg(4)
        title: qsTr("Test the radio")
        Line {
            mark: wizard.setup.cable.found ? "ok" : "bad"
            text: qsTr("Cable")
            note: wizard.setup.cable.name
        }
        Line {
            objectName: "test_sound"
            text: qsTr("Sound from the radio")
            mark: wizard.setup.test.running === false ? "bad" : !wizard.sound ? "" : wizard.sound.ok ? "ok" : "bad"
            note: wizard.setup.test.running === false ? qsTr("The modem isn't running. Choose the sound card in Settings.")
                : !wizard.sound ? qsTr("Listening…")
                : wizard.sound.note ? qsTr("%1. %2").arg(wizard.sound.text).arg(wizard.sound.note) : wizard.sound.text
        }
        Line {
            objectName: "test_light"
            mark: wizard.tx === "failed" || wizard.light === "no" ? "bad" : wizard.light === "yes" ? "ok" : ""
            text: wizard.tx === "failed" ? qsTr("The radio can't be made to transmit")
                : wizard.tx === "keyed" ? qsTr("Look at the radio: it is transmitting now")
                : wizard.light === "yes" ? qsTr("The radio transmits")
                : wizard.light === "no" ? qsTr("The radio didn't transmit")
                : wizard.tx === "done" ? qsTr("Did the red light on the radio come on?")
                : qsTr("Transmission")
            note: wizard.tx === "failed" ? wizard.setup.test.why
                : wizard.tx === "keyed" || wizard.light === "yes" ? ""
                : wizard.light === "no" ? qsTr("Check that the cable is pushed all the way into the radio, and that the radio may transmit on this channel. Then test again.")
                : wizard.tx === "done" ? qsTr("The radio transmitted for 2 seconds.")
                : qsTr("The radio will transmit for 2 seconds. Choose a free frequency, then press Test.")
            Wide { objectName: "light_yes"; visible: wizard.tx === "done" && wizard.light === ""; text: qsTr("Yes"); onClicked: wizard.light = "yes" }
            Wide { objectName: "light_no"; visible: wizard.tx === "done" && wizard.light === ""; text: qsTr("No"); onClicked: wizard.light = "no" }
        }
        Wide {
            objectName: "test_again"
            highlighted: wizard.light !== "yes"
            enabled: wizard.tx !== "keyed"
            text: wizard.tx === "" ? qsTr("Test") : qsTr("Test again")
            onClicked: { wizard.light = ""; wizard.setup.transmit() }
        }
        foot: [
            Wide { visible: !wizard.alone; text: qsTr("Back"); onClicked: wizard.back() },
            Wide {
                objectName: "finish"
                highlighted: wizard.light === "yes"
                text: qsTr("Finish")
                onClicked: { wizard.setup.finish(); wizard.close() }
            }
        ]
    }
}
