import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One screen of the files and of the setup wizard: a heading, what is under it
// (scrolled when it doesn't fit, as with Android's largest text), and the
// buttons that stay at the bottom.
ColumnLayout {
    id: step
    property string title: ""
    property string mark: ""  // "ok", "bad" or none, before the title
    property string above: "" // a small line over it
    default property alias content: column.data
    property alias foot: footRow.data
    spacing: 0

    ScrollView {
        id: view
        Layout.fillWidth: true
        Layout.fillHeight: true
        contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ColumnLayout {
            id: column
            x: 20
            width: view.availableWidth - 40
            spacing: 12
            Label {
                Layout.fillWidth: true
                Layout.topMargin: 16
                text: step.above
                visible: text !== ""
                color: Colors.dim
                wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.topMargin: step.above === "" ? 16 : 0
                spacing: 8
                Label {
                    text: step.mark === "ok" ? "\u2713" : "!"
                    visible: step.mark !== ""
                    color: step.mark === "ok" ? Colors.good : Colors.error
                    font.bold: true
                    font.pixelSize: heading.font.pixelSize
                    Layout.alignment: Qt.AlignTop
                    Accessible.ignored: true  // the heading says it in words
                }
                Label {
                    id: heading
                    objectName: "heading"
                    Layout.fillWidth: true
                    text: step.title
                    font.bold: true
                    font.pixelSize: Math.round(step.pixels * 1.5)
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText  // another station's name may be in it
                    Accessible.role: Accessible.Heading
                    Accessible.name: text
                }
            }
        }
    }
    RowLayout {
        id: footRow
        Layout.fillWidth: true
        Layout.leftMargin: 20
        Layout.rightMargin: 20
        Layout.topMargin: 8
        Layout.bottomMargin: 12
        spacing: 12
    }
    readonly property int pixels: ApplicationWindow.window ? ApplicationWindow.window.simplePixels : 18
}
