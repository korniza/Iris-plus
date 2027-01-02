import QtQuick
import QRQDelta

// rigsettings.hpp's RigSettings: an interface on USB whose permission TestHost has.
QtObject {
    property string keying: TestHost.cable ? "rts" : "vox"
    property string connection: "usb"
    property int model: 0
    property string modelLabel: "None (keying only)"
    property var devices: []
    property string device: TestHost.cable ? "usb:10c4:ea60" : ""
    property bool devicePermitted: TestHost.permitted
    property bool bluetoothReady: false
    property string host: ""
    property int baud: 0
    property string pttAudio: "mic"
    property bool pttAudioSupported: false
    property string otherLine: "default"
    property string error: ""
    signal changed()
    function findModels(query) { return [] }
    function refreshDevices() {}
    function requestPermission() { TestHost.asked = true; TestHost.permitted = true; devicesChanged() }
}
