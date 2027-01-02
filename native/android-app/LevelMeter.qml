import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The input level as a bar in dBFS (SSTVAE's LevelMeter): linear would
// squash everything an operator tunes by into the leftmost pixels. Three
// zones: too quiet (amber), good (green, deliberately wide), clipping (red),
// in the colours of docs/ui-guidelines.md section 5. The words beside the
// bar, not over it: over the fill they lost their contrast.
Rectangle {
    id: root
    color: Colors.scope  // under the waterfall, edge to edge with it
    implicitHeight: layout.implicitHeight + 16

    property real peak: 0.0  // 0..1 linear

    readonly property real floorDb: -60
    readonly property real db: peak > 0 ? 20 * Math.log(peak) / Math.LN10 : floorDb
    readonly property real frac: Math.max(0, Math.min(1, (db - floorDb) / (0 - floorDb)))
    readonly property string words: peak <= 0 ? qsTr("No audio")
        : (db > -3 ? qsTr("Too loud") : db > -30 ? qsTr("Level good") : qsTr("Quiet")) + "  " + qsTr("%1 dBFS").arg(db.toFixed(0))

    RowLayout {
        id: layout
        anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; leftMargin: 16; rightMargin: 16 }
        spacing: 12
        Item {
            id: bar
            Layout.fillWidth: true
            Layout.preferredHeight: 10
            function xFor(d) { return width * Math.max(0, (d - root.floorDb) / (0 - root.floorDb)) }

            Rectangle {
                anchors.fill: parent
                radius: 5
                color: "#2a2452"
            }
            Rectangle {  // the good band, behind the bar
                x: bar.xFor(-30)
                width: bar.xFor(-6) - x
                height: parent.height
                color: "#403cb44b"  // Qt colours are #AARRGGBB
            }
            Rectangle {
                height: parent.height
                width: root.frac * parent.width
                radius: 5
                color: root.db > -3 ? Colors.tx : root.db > -30 ? "#3cb44b" : Colors.busy
                Behavior on width { NumberAnimation { duration: 80 } }
            }
        }
        Label {
            text: root.words
            color: Colors.scopeText
            font.pixelSize: ApplicationWindow.window ? ApplicationWindow.window.smallPixels : 12
        }
    }
}
