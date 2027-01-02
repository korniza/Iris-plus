import QtQuick
import QRQDelta

// tnc.hpp's Tnc as Main.qml uses it, over the test's own station.
QtObject {
    readonly property bool running: TestHost.running
    readonly property bool starting: false
    readonly property string status: running ? "Listening · KISS 8100, VARA 8300" : "Stopped"
    readonly property bool ptt: false
    readonly property bool busy: false
    readonly property string frequency: ""
    readonly property string counters: ""
    property string callsign: ""
    property var inputDevices: ["System default", "USB PnP Sound Device"]
    property var outputDevices: inputDevices
    property string inputDevice: inputDevices[0]
    property string outputDevice: inputDevices[0]
    property double txLevelDb: -6
    property int kissPort: 8100
    property int varaPort: 8300
    property bool listenAll: false
    property string broadcastMode: ""
    property var broadcastModes: [{ text: "Default", value: "" }]
    property var addresses: []
    signal changed()
    signal settingsChanged()
    signal logAppended(var lines)
    signal logCleared()
    signal error(string message)
    function logLines() { return ["12:40:01 heard f55 x4 from SV1XYZ, SNR 18.0 dB: OK"] }
    function start() { TestHost.start() }
    function stop() { TestHost.stop() }
    function refreshDevices() {}
    function clearLog() {}
    function shareLog() {}
    function moveToBackground() { TestHost.backgrounded = true }
    function fontScale() { return TestHost.fontScale }
}
