import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// A button as the GUI's and the web page's: an outline on the panel, or, for a
// screen's main button (`highlighted`), filled. Material's own is a pill whose
// colours and shadow don't come from Colors.
Button {
    id: button
    font.capitalization: Font.MixedCase
    font.bold: true
    topInset: 4
    bottomInset: 4
    leftPadding: 18
    rightPadding: 18
    Material.foreground: highlighted ? "white" : Colors.text
    contentItem: Label {
        text: button.text
        font: button.font
        color: button.highlighted ? "white" : Colors.text
        opacity: button.enabled ? 1 : 0.5
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.Wrap
    }
    background: Rectangle {
        implicitHeight: 40  // and the insets: a 48 dp target
        radius: 10
        color: button.highlighted ? Colors.primary : button.down ? Colors.raised : Colors.panel
        border.width: button.visualFocus ? 2 : 1
        border.color: button.visualFocus ? (button.highlighted ? Colors.text : Colors.accent) : button.highlighted ? Colors.primary : Colors.edge
        opacity: button.enabled ? 1 : 0.5
    }
}
