import QtCore
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QRQDelta

// Two screens behind a bottom tab bar: the files (FM: FilesPage.qml), or with
// those turned off the modem (waterfall, level, start and stop, activity log);
// and the settings (callsign, audio, rig), from which the modem's screen is
// reached where the files have its tab. The setup wizard covers them.
ApplicationWindow {
    id: window
    visible: true
    title: Application.name

    // The palette of docs/ui-guidelines.md section 5 on Material's controls.
    color: Colors.bg
    Material.theme: Colors.dark ? Material.Dark : Material.Light
    Material.background: Colors.bg
    Material.foreground: Colors.text
    Material.accent: Colors.accent
    Material.primary: Colors.primary

    // Android's font size setting, which Qt's Material style doesn't apply
    // (tnc.hpp fontScale): on the window's font, so every control has it, and
    // small text as a share of that rather than in fixed pixels.
    property real fontScale: tnc.fontScale()
    readonly property int basePixels: 14  // the Material style's body text
    font.pixelSize: Math.round(basePixels * fontScale)
    readonly property int smallPixels: Math.round(font.pixelSize * 0.86)
    readonly property int simplePixels: Math.round(font.pixelSize * 1.25)  // the files' and the wizard's, for eyes of any age
    Connections {
        target: Qt.application
        function onStateChanged() { if (Qt.application.state === Qt.ApplicationActive) window.fontScale = tnc.fontScale() }
    }

    Tnc {
        id: tnc
        onError: function(message) {
            errorText.text = message
            errorDialog.open()
        }
    }
    RigSettings { id: rigSettings }
    PhoneFiles {
        id: phoneFiles
        onError: function(message) {
            errorText.text = message
            errorDialog.open()
        }
        onOnChanged: window.page = on ? "files" : "modem"
    }
    PhoneSetup { id: phoneSetup }

    property string page: phoneFiles.on ? "files" : "modem"  // files, modem, settings
    readonly property var tabPages: phoneFiles.on ? ["files", "settings"] : ["modem", "settings"]
    // Another station waits for an answer: in front of whatever shows.
    Connections {
        target: filesPage
        function onAskingChanged() { if (filesPage.asking && wizard.step === 0) window.page = "files" }
    }

    // ---- screen reader announcements (docs/ui-guidelines.md section 3), as
    // the GUI's and the web UI's: "session" (the default) tells changes of the
    // status line's link state (Stopped included); "all" adds BUSY and TX,
    // which change every turn; "off" tells nothing. Nothing on the first state.
    Settings {
        id: prefs
        category: "screen_reader"
        property string announce: "session"
    }
    Settings {
        id: screenPrefs
        category: "screen"
        property string appearance: "system"
    }
    Binding { target: Colors; property: "appearance"; value: screenPrefs.appearance }
    property string lastAnnouncement: ""  // what was last said: for a test
    property var said: null
    function announce(text) {
        if (prefs.announce === "off" || text === "") return
        lastAnnouncement = text
        pages.Accessible.announce(text)
    }
    function tell() {
        const now = { link: tnc.status.split(" · ")[0], busy: tnc.busy, tx: tnc.ptt }
        if (said) {
            const news = []
            if (now.link !== said.link) news.push(now.link)
            if (prefs.announce === "all") {
                if (now.busy !== said.busy) news.push(now.busy ? qsTr("BUSY on") : qsTr("BUSY off"))
                if (now.tx !== said.tx) news.push(now.tx ? qsTr("TX on") : qsTr("TX off"))
            }
            announce(news.join(". "))
        }
        said = now
    }
    Connections { target: tnc; function onChanged() { window.tell() } }
    Component.onCompleted: {
        tell()
        if (phoneSetup.first) wizard.open(1)
        else if (phoneSetup.startsModem && !tnc.running) tnc.start()  // for files it has to be there, not remembered
    }

    component Lamp: Label {
        property bool lit
        property color litColor
        // Its state in its name, so a screen reader can look it up at any time,
        // whatever is announced (docs/ui-guidelines.md section 3).
        Accessible.name: (lit ? qsTr("%1: on") : qsTr("%1: off")).arg(text)
        font.bold: true
        horizontalAlignment: Text.AlignHCenter
        leftPadding: 12; rightPadding: 12; topPadding: 5; bottomPadding: 5
        color: lit ? "black" : Colors.dim
        background: Rectangle {
            radius: 7
            color: parent.lit ? parent.litColor : "transparent"
            border.color: parent.lit ? parent.litColor : Colors.dim
        }
    }

    // A settings group: its title, then its settings on a panel.
    component Title: Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.bold: true
        font.pixelSize: Math.round(window.font.pixelSize * 1.1)
        Layout.topMargin: 12
    }
    component Panel: Rectangle {
        default property alias content: column.data
        Layout.fillWidth: true
        implicitHeight: column.implicitHeight + 2 * column.anchors.margins
        radius: 12
        color: Colors.panel
        border.color: Colors.line
        ColumnLayout {
            id: column
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 14 }
            spacing: 6
        }
    }
    component Hint: Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: window.smallPixels
        color: Colors.dim
    }

    // Back goes back where there is somewhere to. Else, while the modem runs, it sends the app to the background: ending the
    // activity would end the process, and the modem with it. Stopped, Back
    // leaves as Android users expect.
    onClosing: function(close) {
        if (wizard.back() || (window.page === "files" && filesPage.back())) {
            close.accepted = false
        } else if (window.page === "modem" && phoneFiles.on) {
            window.page = "settings"
            close.accepted = false
        } else if (tnc.running) {
            tnc.moveToBackground()
            close.accepted = false
        }
    }

    // Edge-to-edge (targetSdk 35+): inset from the system bars ourselves.
    header: ToolBar {
        topPadding: SafeArea.margins.top
        Material.foreground: Colors.text
        background: Rectangle {
            implicitHeight: 56
            color: Colors.bg
        }
        contentItem: RowLayout {
            spacing: 8
            Image {
                source: "qrc:/icons/logo.png"
                sourceSize: Qt.size(128, 128)
                mipmap: true
                Layout.preferredWidth: 30
                Layout.preferredHeight: 30
                Layout.leftMargin: 16
                Accessible.ignored: true  // the name is beside it
            }
            Label {
                text: Application.name
                font.bold: true
                font.pixelSize: Math.round(window.font.pixelSize * 1.35)
                fontSizeMode: Text.HorizontalFit  // smaller before it is cut, at a large font size
                minimumPixelSize: window.font.pixelSize / 2
                Layout.fillWidth: true
            }
            // The lamps, as the other front ends': always there, lit with black
            // text on their colour, unlit an outline (docs/ui-guidelines.md section 5).
            Lamp { text: qsTr("BUSY"); lit: tnc.busy; litColor: Colors.busy }
            Lamp { text: qsTr("TX"); lit: tnc.ptt; litColor: Colors.tx; Layout.rightMargin: 16 }
        }
    }

    footer: TabBar {
        id: tabs
        visible: wizard.step === 0
        bottomPadding: SafeArea.margins.bottom
        background: Rectangle {
            color: Colors.panel
            Rectangle { width: parent.width; height: 1; color: Colors.line }
        }
        component Tab: TabButton {
            display: AbstractButton.TextUnderIcon
            icon.width: 24
            icon.height: 24
            font.capitalization: Font.MixedCase
            font.pixelSize: window.smallPixels
            Material.foreground: Colors.dim  // unselected; the selected one is the accent
        }
        Repeater {
            model: window.tabPages
            Tab {
                required property string modelData
                text: modelData === "files" ? qsTr("Files") : modelData === "modem" ? qsTr("Modem") : qsTr("Settings")
                icon.source: "qrc:/icons/" + modelData + ".png"
                onClicked: window.page = modelData
            }
        }
        Binding {
            target: tabs
            property: "currentIndex"
            value: Math.max(0, window.tabPages.indexOf(window.page === "modem" && phoneFiles.on ? "settings" : window.page))
        }
    }

    StackLayout {
        id: pages
        anchors.fill: parent
        currentIndex: ["files", "modem", "settings"].indexOf(window.page)
        enabled: wizard.step === 0  // behind the wizard: not for the keyboard or a screen reader either
        visible: wizard.step === 0

        // ---- Files
        FilesPage {
            id: filesPage
            files: phoneFiles
            modemStopped: !tnc.running
            onStartModem: tnc.start()
            onTestRadio: wizard.open(4)
            onAnnounce: function(text) { window.announce(text) }
        }

        // ---- Modem
        ColumnLayout {
            spacing: 0

            Waterfall {
                id: waterfall
                // A picture: named, and described with what an operator acts on from it.
                Accessible.role: Accessible.Graphic
                Accessible.name: qsTr("Waterfall")
                Accessible.description: qsTr("The receive spectrum, 0 to %1 kHz, newest at the top. %2").arg(waterfall.displayKhz).arg(level.words)
                Layout.fillWidth: true
                Layout.preferredHeight: window.height * (window.fontScale > 1.3 ? 0.2 : 0.3)  // large text needs the room
            }
            LevelMeter {
                id: level
                Layout.fillWidth: true
                peak: waterfall.peak
            }
            Label {  // the link state (Stopped, Listening, Connected to ...)
                id: link
                Layout.fillWidth: true
                Layout.margins: 16
                Layout.bottomMargin: 0
                text: tnc.status.split(" · ")[0]
                wrapMode: Text.Wrap
                font.bold: true
                font.pixelSize: Math.round(window.font.pixelSize * (text.length > 40 ? 1.1 : 1.6))  // a reason it stopped is long
            }
            Label {  // what else the status has, and the dial
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                text: tnc.status.split(" · ").slice(1).concat(tnc.frequency !== "" ? [tnc.frequency] : []).join(", ")
                visible: text !== ""
                color: Colors.dim
                wrapMode: Text.Wrap
            }
            PlainButton {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                Layout.topMargin: 8
                Layout.preferredHeight: Math.max(60, implicitHeight)
                font.pixelSize: Math.round(window.font.pixelSize * 1.15)
                highlighted: !tnc.running && !tnc.starting  // Stop is an ordinary button
                text: tnc.starting ? qsTr("Starting…") : tnc.running ? qsTr("Stop") : qsTr("Start")
                enabled: !tnc.starting
                onClicked: tnc.running ? tnc.stop() : tnc.start()
            }
            Label {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                text: tnc.counters
                visible: text !== ""
                color: Colors.error
                font.pixelSize: window.smallPixels
                wrapMode: Text.Wrap
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                Label { text: qsTr("Log"); font.bold: true; font.pixelSize: Math.round(window.font.pixelSize * 1.1); Layout.fillWidth: true }
                ToolButton { text: qsTr("Share"); Material.foreground: Colors.accent; font.capitalization: Font.MixedCase; onClicked: tnc.shareLog() }
                ToolButton { text: qsTr("Clear"); Material.foreground: Colors.accent; font.capitalization: Font.MixedCase; onClicked: tnc.clearLog() }
            }
            ListView {
                id: log
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                clip: true
                // Appended to, never replaced: a new model would reset the scroll position.
                model: ListModel { id: logModel }
                ScrollBar.vertical: ScrollBar {}
                delegate: Label {
                    required property string line
                    width: log.width
                    text: line
                    font.family: "monospace"
                    font.pixelSize: window.smallPixels
                    topPadding: 3; bottomPadding: 3
                    wrapMode: Text.Wrap
                    color: line.indexOf(" ERROR: ") >= 0 ? Colors.error
                         : line.indexOf(" WARNING: ") >= 0 || line.indexOf("Incomplete data") >= 0 ? Colors.busyText : Colors.text
                }

                // Follow new lines while at the bottom. Decided by where the user left
                // the view, not by atYEnd when a line lands: the line has already
                // grown the content by then, so the view no longer reads as at the end.
                property bool follow: true
                onMovementEnded: follow = atYEnd

                function add(lines) {
                    for (const l of lines) logModel.append({ line: l })
                    if (logModel.count > 500) logModel.remove(0, logModel.count - 500)
                    if (follow) Qt.callLater(positionViewAtEnd)
                }
                Component.onCompleted: add(tnc.logLines())
                Connections {
                    target: tnc
                    function onLogAppended(lines) { log.add(lines) }
                    function onLogCleared() {
                        logModel.clear()
                        log.follow = true
                    }
                }
            }
        }

        // ---- Settings
        ScrollView {
            id: settingsView
            contentWidth: availableWidth

            ColumnLayout {
                width: settingsView.availableWidth - 32
                x: 16
                spacing: 8

                Label {
                    Layout.fillWidth: true
                    Layout.topMargin: 8
                    text: qsTr("Changes take effect the next time the modem starts.")
                    visible: tnc.running
                    wrapMode: Text.Wrap
                    color: Colors.busyText
                }

                Title { text: qsTr("Station") }
                Panel {
                    Label { id: callsignLabel; text: qsTr("Callsign"); color: Colors.dim }
                    TextField {
                        Accessible.name: callsignLabel.text
                        Layout.fillWidth: true
                        text: tnc.callsign
                        inputMethodHints: Qt.ImhUppercaseOnly | Qt.ImhNoPredictiveText
                        onTextEdited: tnc.callsign = text
                    }
                    PlainButton {
                        objectName: "set_up"
                        Layout.fillWidth: true
                        visible: phoneFiles.available
                        text: qsTr("Set up the radio…")
                        onClicked: wizard.open(3)
                    }
                    PlainButton {
                        objectName: "modem_screen"
                        Layout.fillWidth: true
                        visible: phoneFiles.on
                        text: qsTr("Modem screen")
                        onClicked: window.page = "modem"
                    }
                    Switch {
                        id: filesSwitch
                        objectName: "files_on"
                        visible: phoneFiles.available
                        Layout.fillWidth: true
                        text: qsTr("Send and receive files")
                        contentItem: Label {
                            text: filesSwitch.text
                            wrapMode: Text.Wrap
                            verticalAlignment: Text.AlignVCenter
                            leftPadding: filesSwitch.indicator.width + filesSwitch.spacing
                        }
                        checked: phoneFiles.on
                        onToggled: { const on = checked; phoneFiles.on = on; window.page = "settings" }
                        Accessible.name: text
                        Accessible.description: filesHint.text
                    }
                    Hint {
                        id: filesHint
                        visible: phoneFiles.available
                        text: qsTr("The Files page. While no other program is connected, calls from stations that send a file are answered.")
                    }
                }
                Title { text: qsTr("Audio") }
                Panel {
                    Label { id: inputLabel; text: qsTr("Input (from the radio)"); color: Colors.dim }
                    ComboBox {
                        id: inputBox
                        Accessible.name: inputLabel.text
                        Layout.fillWidth: true
                        model: tnc.inputDevices
                        function sync() { currentIndex = Math.max(0, model.indexOf(tnc.inputDevice)) }
                        Component.onCompleted: sync()
                        onModelChanged: sync()
                        Connections { target: tnc; function onSettingsChanged() { inputBox.sync() } }  // the wizard's choice
                        onActivated: tnc.inputDevice = currentText
                    }
                    Label { id: outputLabel; text: qsTr("Output (to the radio)"); color: Colors.dim }
                    ComboBox {
                        id: outputBox
                        Accessible.name: outputLabel.text
                        Layout.fillWidth: true
                        model: tnc.outputDevices
                        function sync() { currentIndex = Math.max(0, model.indexOf(tnc.outputDevice)) }
                        Component.onCompleted: sync()
                        onModelChanged: sync()
                        Connections { target: tnc; function onSettingsChanged() { outputBox.sync() } }
                        onActivated: tnc.outputDevice = currentText
                    }
                    PlainButton { text: qsTr("Refresh devices"); onClicked: tnc.refreshDevices() }
                    Label { id: txLevelLabel; text: qsTr("Transmit level: %1 dB").arg(tnc.txLevelDb.toFixed(0)); color: Colors.dim }
                    Slider {
                        Accessible.name: txLevelLabel.text
                        Accessible.description: txLevelHint.text
                        Layout.fillWidth: true
                        from: -30; to: 0; stepSize: 1
                        value: tnc.txLevelDb
                        onMoved: tnc.txLevelDb = value
                    }
                    Hint {
                        id: txLevelHint
                        text: qsTr("Set the radio's input so the transmit level here stays near 0 dB "
                                   + "without ALC action. The receive level is good anywhere in the green.")
                    }
                }
                Title { text: qsTr("Broadcast") }
                Panel {
                    Label { id: broadcastLabel; text: qsTr("Broadcast mode"); color: Colors.dim }
                    ComboBox {
                        Accessible.name: broadcastLabel.text
                        Accessible.description: broadcastHint.text
                        id: broadcastBox
                        Layout.fillWidth: true
                        textRole: "text"
                        valueRole: "value"
                        model: tnc.broadcastModes
                        function sync() { currentIndex = Math.max(0, indexOfValue(tnc.broadcastMode)) }
                        Component.onCompleted: sync()
                        onModelChanged: Qt.callLater(sync)
                        onActivated: tnc.broadcastMode = currentValue
                    }
                    Hint {
                        id: broadcastHint
                        text: qsTr("The mode KISS frames go out in, until an application picks one with BCAST MODE. "
                                   + "A slower, narrower mode reaches further; a faster one takes less air time.")
                    }
                }
                Title { text: qsTr("Rig control") }
                Panel {
                    RigPane {
                        Layout.fillWidth: true
                        rig: rigSettings
                    }
                }
                Title { text: qsTr("Connecting an application") }
                Panel {
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        // Whole sentences with placeholders, for translation (docs/ui-guidelines.md section 6).
                        text: (tnc.listenAll && tnc.addresses.length > 0
                               ? qsTr("KISS on port %1, VARA HF-style commands on port %2 (data on %3), at 127.0.0.1 "
                                      + "from this phone, or %4 from the network.").arg(tnc.addresses.join(qsTr(" or ")))
                               : qsTr("KISS on port %1, VARA HF-style commands on port %2 (data on %3), at 127.0.0.1 "
                                      + "from this phone."))
                              .arg(tnc.kissPort).arg(tnc.varaPort).arg(tnc.varaPort + 1)
                    }
                    Switch {
                        id: listenAllSwitch
                        // Fills the width and wraps its words: at a large font size its
                        // one line was wider than the phone, and widened the whole page.
                        Layout.fillWidth: true
                        text: qsTr("Accept connections from the network")
                        contentItem: Label {
                            text: listenAllSwitch.text
                            wrapMode: Text.Wrap
                            verticalAlignment: Text.AlignVCenter
                            leftPadding: listenAllSwitch.indicator.width + listenAllSwitch.spacing
                        }
                        checked: tnc.listenAll
                        onToggled: tnc.listenAll = checked
                        Accessible.name: text
                        Accessible.description: listenAllHint.text
                    }
                    Hint {
                        id: listenAllHint
                        text: qsTr("Listens on every interface (0.0.0.0) instead of this phone only. Anyone "
                                   + "who can reach the phone can then use the TNC, and transmit with your "
                                   + "callsign: use it only on a network you trust.")
                    }
                }
                // The GUI's Main window group, as a phone has it.
                Title { text: qsTr("Screen") }
                Panel {
                    Label { id: languageLabel; text: qsTr("Language"); color: Colors.dim }
                    ComboBox {
                        id: languageBox
                        objectName: "language"
                        Layout.fillWidth: true
                        Accessible.name: languageLabel.text
                        textRole: "name"
                        valueRole: "code"
                        model: phoneSetup.languages
                        function sync() { currentIndex = Math.max(0, indexOfValue(phoneSetup.language)) }
                        Component.onCompleted: sync()
                        onActivated: phoneSetup.language = currentValue
                        Connections { target: phoneSetup; function onLanguageChanged() { Qt.callLater(languageBox.sync) } }
                    }
                    Label { id: appearanceLabel; text: qsTr("Appearance"); color: Colors.dim }
                    ComboBox {
                        objectName: "appearance"
                        Layout.fillWidth: true
                        Accessible.name: appearanceLabel.text
                        textRole: "text"
                        valueRole: "value"
                        model: [
                            { text: qsTr("Same as the system"), value: "system" },
                            { text: qsTr("Light"), value: "light" },
                            { text: qsTr("Dark"), value: "dark" }
                        ]
                        function sync() { currentIndex = Math.max(0, indexOfValue(screenPrefs.appearance)) }
                        Component.onCompleted: sync()
                        onModelChanged: Qt.callLater(sync)  // in another language
                        onActivated: screenPrefs.appearance = currentValue
                    }
                    Label { id: announceLabel; text: qsTr("Screen reader announcements"); color: Colors.dim }
                    ComboBox {
                        Layout.fillWidth: true
                        Accessible.name: announceLabel.text
                        Accessible.description: announceHint.text
                        textRole: "text"
                        valueRole: "value"
                        model: [
                            { text: qsTr("Off"), value: "off" },
                            { text: qsTr("Session and errors"), value: "session" },
                            { text: qsTr("Session, errors, BUSY and TX"), value: "all" }
                        ]
                        function sync() { currentIndex = Math.max(0, indexOfValue(prefs.announce)) }
                        Component.onCompleted: sync()
                        onModelChanged: Qt.callLater(sync)
                        onActivated: prefs.announce = currentValue
                    }
                    Hint {
                        id: announceHint
                        text: qsTr("What a screen reader is told as it happens. BUSY and TX change every turn.")
                    }
                }
                Label {
                    Layout.fillWidth: true
                    Layout.bottomMargin: 16
                    font.pixelSize: window.smallPixels
                    wrapMode: Text.Wrap
                    text: qsTr("%1 %2. Created and maintained by %3.").arg(Application.name).arg(Application.version).arg("SY1EKQ")
                }
            }
        }
    }

    SetupWizard {
        id: wizard
        anchors.fill: parent
        setup: phoneSetup
        rig: rigSettings
        onStartModem: if (!tnc.running) tnc.start()
        onFinished: {
            tnc.refreshDevices()
            tnc.settingsChanged()
            rigSettings.changed()
            window.page = phoneFiles.on ? "files" : "modem"
        }
    }
    // What was said in C++, in the words of the language picked.
    Connections { target: phoneSetup; function onLanguageChanged() { phoneFiles.refresh(); tnc.settingsChanged(); rigSettings.changed() } }

    Dialog {
        id: errorDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(parent ? parent.width - 48 : 300, 420)
        modal: true
        title: Application.name
        standardButtons: Dialog.Ok
        Label {
            id: errorText
            width: parent.width
            wrapMode: Text.Wrap
        }
    }
}
