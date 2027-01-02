import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Dialogs
import QtQuick.Layouts

// Sending a file to another station and receiving one, for somebody who knows
// nothing of modems (docs/files.md). Home (the button, the contacts), then one
// step at a time. What each says is app/files_view.hpp's; this draws it.
Pane {
    id: page
    required property var files  // PhoneFiles
    property bool modemStopped: false
    property string at: "home"  // home, station, contact, who, received; a transfer or a file to send shows over them
    property var station: ({})  // at "station" and "contact"
    property bool asking: page.files.view.page === "asking"
    signal startModem()
    signal testRadio()
    signal announce(string text)

    readonly property var view: page.files.view
    readonly property bool moving: view.page !== undefined && view.page !== "home"
    readonly property bool choosing: page.files.offered.name !== undefined
    readonly property string showing: moving ? "transfer" : choosing ? (page.files.offered.call ? "confirm" : "who") : at
    readonly property int pixels: ApplicationWindow.window ? ApplicationWindow.window.simplePixels : 18

    padding: 0
    font.pixelSize: pixels
    background: Rectangle { color: Colors.bg }

    // Android's Back: one step back, or false where there is none.
    function back() {
        if (moving) return false
        if (choosing) { page.files.cancel(); return true }
        if (at === "contact" && station.saved) { at = "station"; return true }
        if (at !== "home") { at = "home"; return true }
        return false
    }
    function chooseFile(call) {
        picker.call = call
        picker.open()
    }
    function titled(s) { return s.name ? qsTr("%1, %2").arg(s.name).arg(s.call) : s.call }

    property string lastPage: "home"
    Connections {
        target: page.files
        function onChanged() {
            const now = page.view.page !== undefined ? page.view.page : "home"
            if (now === page.lastPage) return
            page.lastPage = now
            if (now !== "home") { page.at = "home"; page.announce(page.view.title) }
        }
    }

    FileDialog {
        id: picker
        property string call: ""
        title: qsTr("Send file")
        onAccepted: page.files.offer(selectedFile, call)
    }

    component Dim: Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: Colors.dim
        textFormat: Text.PlainText
    }
    component Words: Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
    }
    component Wide: PlainButton {
        Layout.fillWidth: true
        implicitHeight: Math.max(60, implicitContentHeight + topPadding + bottomPadding)
    }
    component Card: Rectangle {
        default property alias content: inside.data
        Layout.fillWidth: true
        implicitHeight: inside.implicitHeight + 24
        radius: 12
        color: Colors.panel
        border.color: Colors.line
        ColumnLayout {
            id: inside
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 12; leftMargin: 16; rightMargin: 16 }
            spacing: 2
        }
    }
    // A station or a file in a list: two lines, all of it a button.
    component Row2: ItemDelegate {
        id: row
        property string about: ""
        property bool on: false
        Layout.fillWidth: true
        topPadding: 12
        bottomPadding: 12
        Accessible.name: text
        Accessible.description: about
        background: Rectangle {
            radius: 12
            color: row.down ? Colors.raised : Colors.panel
            border.width: row.visualFocus ? 2 : 1
            border.color: row.visualFocus ? Colors.accent : Colors.line
        }
        contentItem: RowLayout {
            spacing: 8
            ColumnLayout {
                spacing: 0
                Words { text: row.text; font.bold: true }
                RowLayout {
                    spacing: 6
                    Rectangle {
                        implicitWidth: 12
                        implicitHeight: 12
                        radius: 6
                        color: Colors.good
                        visible: row.on
                    }
                    Dim { text: row.about; font.pixelSize: Math.round(page.pixels * 0.86) }
                }
            }
            Label { text: "\u203A"; font.pixelSize: Math.round(page.pixels * 1.4); color: Colors.dim; Accessible.ignored: true }
        }
    }

    // ---- home
    Step {
        objectName: "home"
        anchors.fill: parent
        visible: page.showing === "home"
        title: page.view.title !== undefined && !page.moving ? page.view.title : qsTr("Ready")
        Words { objectName: "hint"; text: page.view.hint !== undefined ? page.view.hint : ""; visible: text !== "" }
        Wide {
            objectName: "start_modem"
            visible: page.modemStopped
            highlighted: true
            text: qsTr("Start the modem")
            onClicked: page.startModem()
        }
        Wide {
            objectName: "send_file"
            highlighted: !page.modemStopped
            enabled: page.view.ready === true
            font.pixelSize: Math.round(page.pixels * 1.2)
            implicitHeight: Math.max(76, implicitContentHeight + topPadding + bottomPadding)
            text: qsTr("Send file…")
            onClicked: page.chooseFile("")
        }
        Wide {
            objectName: "take_photo"
            enabled: page.view.ready === true
            text: qsTr("Take a photo and send it…")
            onClicked: page.files.takePhoto("")
        }
        Dim {
            visible: stations.count === 0
            text: qsTr("Stations appear here by themselves when your radio hears them. You can also add a contact.")
        }
        Repeater {
            id: stations
            model: page.view.stations !== undefined ? page.view.stations : []
            Row2 {
                required property var modelData
                objectName: "station_" + modelData.call
                text: page.titled(modelData)
                about: modelData.status
                on: modelData.on
                onClicked: { page.station = modelData; page.at = "station" }
            }
        }
        Wide {
            objectName: "add_contact"
            text: qsTr("Add contact…")
            onClicked: { page.station = {}; page.at = "contact" }
        }
        Wide {
            objectName: "received_files"
            Layout.bottomMargin: 12
            text: page.view.unseen > 0 ? qsTr("Received files (%1 new)").arg(page.view.unseen) : qsTr("Received files")
            onClicked: page.at = "received"
        }
    }

    // ---- one station
    Step {
        objectName: "station"
        anchors.fill: parent
        visible: page.showing === "station"
        title: page.station.call ? page.titled(page.station) : ""
        Dim { text: page.station.status !== undefined ? page.station.status : "" }
        Wide {
            objectName: "station_send"
            highlighted: true
            enabled: page.view.ready === true
            text: qsTr("Send file…")
            onClicked: page.chooseFile(page.station.call)
        }
        Wide {
            objectName: "station_photo"
            enabled: page.view.ready === true
            text: qsTr("Take a photo and send it…")
            onClicked: page.files.takePhoto(page.station.call)
        }
        Wide {
            objectName: "station_edit"
            text: page.station.saved ? qsTr("Edit contact…") : qsTr("Add to my contacts…")
            onClicked: page.at = "contact"
        }
        foot: Wide { text: qsTr("Back"); onClicked: page.back() }
    }

    // ---- a contact, to add or to change
    Step {
        id: contact
        objectName: "contact"
        anchors.fill: parent
        visible: page.showing === "contact"
        title: page.station.saved ? qsTr("Contact") : qsTr("Add contact")
        property string wrong: ""
        onVisibleChanged: if (visible) {
            contactCall.text = page.station.call ? page.station.call : ""
            contactName.text = page.station.name ? page.station.name : ""
            wrong = ""
            if (contactCall.readOnly) contactName.forceActiveFocus()
            else contactCall.forceActiveFocus()
        }
        Words { id: contactCallLabel; text: qsTr("Callsign") }
        TextField {
            id: contactCall
            objectName: "contact_call"
            Layout.fillWidth: true
            readOnly: !!page.station.call
            Accessible.name: contactCallLabel.text
            inputMethodHints: Qt.ImhUppercaseOnly | Qt.ImhNoPredictiveText
            onTextEdited: contact.wrong = ""
        }
        Words { objectName: "contact_error"; text: contact.wrong; visible: text !== ""; color: Colors.error }
        Words { id: contactNameLabel; text: qsTr("Name") }
        TextField {
            id: contactName
            objectName: "contact_name"
            Layout.fillWidth: true
            Accessible.name: contactNameLabel.text
        }
        Dim { text: qsTr("Files from a contact are received without asking you.") }
        Wide {
            objectName: "contact_save"
            highlighted: true
            text: qsTr("Save")
            onClicked: {
                contact.wrong = page.files.setContact(contactCall.text, contactName.text)
                if (contact.wrong === "") page.at = "home"
            }
        }
        Wide {
            objectName: "contact_remove"
            visible: page.station.saved === true
            text: qsTr("Remove")
            onClicked: { page.files.removeContact(page.station.call); page.at = "home" }
        }
        foot: Wide { text: qsTr("Cancel"); onClicked: page.back() }
    }

    // ---- who is it for
    Step {
        id: who
        objectName: "who"
        anchors.fill: parent
        visible: page.showing === "who"
        title: qsTr("Who is it for?")
        property string wrong: ""
        onVisibleChanged: if (visible) { whoCall.text = ""; wrong = "" }
        Repeater {
            model: page.view.stations !== undefined ? page.view.stations : []
            Row2 {
                required property var modelData
                objectName: "to_" + modelData.call
                text: page.titled(modelData)
                about: modelData.status
                on: modelData.on
                onClicked: page.files.to(modelData.call)
            }
        }
        Words { id: whoLabel; text: qsTr("Another station's callsign") }
        TextField {
            id: whoCall
            objectName: "who_call"
            Layout.fillWidth: true
            Accessible.name: whoLabel.text
            inputMethodHints: Qt.ImhUppercaseOnly | Qt.ImhNoPredictiveText
            onTextEdited: who.wrong = ""
            onAccepted: who.wrong = page.files.to(text)
        }
        Words { objectName: "who_error"; text: who.wrong; visible: text !== ""; color: Colors.error }
        foot: [
            Wide { text: qsTr("Cancel"); onClicked: page.files.cancel() },
            Wide { objectName: "who_next"; text: qsTr("Next"); onClicked: who.wrong = page.files.to(whoCall.text) }
        ]
    }

    // ---- before it is sent
    Step {
        id: confirm
        objectName: "confirm"
        anchors.fill: parent
        visible: page.showing === "confirm"
        readonly property var it: page.files.offered
        readonly property var choices: it.choices !== undefined ? it.choices : []
        property bool small: false
        onItChanged: small = it.choices !== undefined && it.choices.length > 0 && it.choices[0].small
        title: it.title !== undefined ? it.title : ""
        Card {
            Words { text: confirm.it.name !== undefined ? confirm.it.name : ""; font.bold: true; wrapMode: Text.WrapAnywhere }
            Dim { text: confirm.it.about !== undefined ? confirm.it.about : "" }
        }
        ButtonGroup { id: sizes }
        Repeater {
            model: confirm.choices
            Option {
                required property var modelData
                objectName: modelData.small ? "small_photo" : "original"
                text: modelData.text
                about: modelData.about
                ButtonGroup.group: sizes
                checked: confirm.small === modelData.small
                onClicked: confirm.small = modelData.small
            }
        }
        Words { objectName: "refused"; text: confirm.it.refused !== undefined ? confirm.it.refused : ""; visible: text !== ""; color: Colors.error }
        Dim { text: confirm.it.warning !== undefined ? confirm.it.warning : "" }
        foot: [
            Wide { text: qsTr("Cancel"); onClicked: page.files.cancel() },
            Wide {
                objectName: "confirm_send"
                highlighted: true
                enabled: page.view.ready === true && confirm.it.refused === undefined
                text: qsTr("Send")
                onClicked: page.files.send(confirm.small)
            }
        ]
    }

    // ---- the transfer, from the call to how it ended
    Step {
        id: transfer
        objectName: "transfer"
        anchors.fill: parent
        visible: page.showing === "transfer"
        readonly property var it: page.view
        readonly property string is: it.page !== undefined ? it.page : ""
        title: page.moving && it.title !== undefined ? it.title : ""
        mark: it.mark !== undefined ? it.mark : ""
        onIsChanged: if (is !== "asking") addContact.checked = false
        Card {
            Words { objectName: "transfer_file"; text: transfer.it.file !== undefined ? transfer.it.file : ""; font.bold: true; wrapMode: Text.WrapAnywhere }
            Dim { text: transfer.it.about !== undefined ? transfer.it.about : "" }
        }
        Label {
            objectName: "percent"
            visible: transfer.it.percent >= 0
            text: (transfer.it.percent !== undefined ? transfer.it.percent : 0) + "%"
            font.bold: true
            font.pixelSize: page.pixels * 3
            Accessible.ignored: true  // the bar says it
        }
        ProgressBar {
            id: bar
            visible: transfer.is === "sending" || transfer.is === "receiving"
            Layout.fillWidth: true
            from: 0
            to: 100
            value: Math.max(0, transfer.it.percent !== undefined ? transfer.it.percent : 0)
            Accessible.name: transfer.title
            background: Rectangle { implicitHeight: 20; radius: 10; color: Colors.raised; border.color: Colors.edge }
            contentItem: Item {
                implicitHeight: 20
                Rectangle { width: Math.max(bar.visualPosition * parent.width, bar.value > 0 ? 20 : 0); height: parent.height; radius: 10; color: Colors.primary }
            }
        }
        Words { objectName: "left"; text: transfer.it.left !== undefined ? transfer.it.left : ""; visible: text !== ""; font.pixelSize: Math.round(page.pixels * 1.15) }
        Repeater {
            model: transfer.it.notes !== undefined ? transfer.it.notes : []
            Dim { required property string modelData; text: modelData }
        }
        Repeater {
            model: transfer.it.checks !== undefined ? transfer.it.checks : []
            Card {
                id: check
                required property string modelData
                required property int index
                Words { text: qsTr("%1. %2").arg(check.index + 1).arg(check.modelData) }
            }
        }
        CheckBox {
            id: addContact
            objectName: "transfer_add"
            visible: transfer.is === "asking"
            Layout.fillWidth: true
            text: transfer.it.add !== undefined ? transfer.it.add : ""
            contentItem: Label {
                text: addContact.text
                leftPadding: addContact.indicator.width + addContact.spacing
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.Wrap
            }
        }
        Wide {
            objectName: "transfer_open"
            visible: transfer.is === "received" && !transfer.it.runs
            highlighted: true
            text: qsTr("Open")
            onClicked: page.files.open(transfer.it.path)
        }
        Wide {
            objectName: "transfer_share"
            visible: transfer.is === "received"
            text: qsTr("Share…")
            onClicked: page.files.share(transfer.it.path)
        }
        Wide {
            objectName: "again"
            visible: !!transfer.it.again
            highlighted: true
            text: transfer.it.again !== undefined ? transfer.it.again : ""
            onClicked: page.files.again()
        }
        Wide {
            objectName: "test_radio"
            visible: transfer.is === "failed" && transfer.it.lost === true
            text: qsTr("Test my radio")
            onClicked: { page.files.dismiss(); page.testRadio() }
        }
        Wide {
            objectName: "another"
            visible: transfer.is === "sent"
            text: qsTr("Send another file…")
            onClicked: { page.files.dismiss(); page.chooseFile("") }
        }
        foot: [
            Wide { objectName: "stop"; visible: !!transfer.it.stop; text: transfer.it.stop !== undefined ? transfer.it.stop : ""; onClicked: page.files.stop() },
            Wide { objectName: "refuse"; visible: transfer.is === "asking"; text: qsTr("Refuse"); onClicked: page.files.answer(false, false) },
            Wide { objectName: "receive"; visible: transfer.is === "asking"; highlighted: true; text: qsTr("Receive"); onClicked: page.files.answer(true, addContact.checked) },
            Wide { objectName: "done"; visible: transfer.is === "sent" || transfer.is === "received"; text: qsTr("Done"); onClicked: page.files.dismiss() },
            Wide { objectName: "close"; visible: transfer.is === "failed"; text: qsTr("Close"); onClicked: page.files.dismiss() }
        ]
    }

    // ---- received
    Step {
        objectName: "received"
        anchors.fill: parent
        visible: page.showing === "received"
        title: qsTr("Received files")
        Dim { visible: got.count === 0; text: qsTr("No files yet.") }
        Repeater {
            id: got
            model: page.view.received !== undefined ? page.view.received : []
            Card {
                id: file
                required property var modelData
                required property int index
                Words { text: file.modelData.fresh ? qsTr("%1 (new)").arg(file.modelData.name) : file.modelData.name; font.bold: true; wrapMode: Text.WrapAnywhere }
                Dim { text: file.modelData.about; font.pixelSize: Math.round(page.pixels * 0.86) }
                RowLayout {
                    spacing: 12
                    Wide {
                        objectName: "open_" + file.index
                        visible: !file.modelData.runs
                        text: qsTr("Open")
                        Accessible.name: qsTr("Open %1").arg(file.modelData.name)
                        onClicked: page.files.open(file.modelData.path)
                    }
                    Wide {
                        text: qsTr("Share…")
                        Accessible.name: qsTr("Share %1").arg(file.modelData.name)
                        onClicked: page.files.share(file.modelData.path)
                    }
                }
            }
        }
        foot: Wide { text: qsTr("Back"); onClicked: page.back() }
    }
}
