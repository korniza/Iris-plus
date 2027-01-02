import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One of several to choose from: a card with its words, a line about it and a
// round mark, all of it the target. The one chosen has the mark filled and the
// accent's edge, so not by colour alone.
RadioButton {
    id: option
    property string about: ""
    Layout.fillWidth: true
    Accessible.name: text
    Accessible.description: about
    leftPadding: 16
    rightPadding: 16
    topPadding: 12
    bottomPadding: 12
    spacing: 14
    indicator: Rectangle {
        x: option.leftPadding
        y: (option.height - height) / 2
        width: 22
        height: 22
        radius: 11
        color: "transparent"
        border.width: 2
        border.color: option.checked ? Colors.accent : Colors.edge
        Rectangle {
            anchors.centerIn: parent
            width: 12
            height: 12
            radius: 6
            color: Colors.accent
            visible: option.checked
        }
    }
    contentItem: ColumnLayout {
        spacing: 0
        Label {
            Layout.fillWidth: true
            Layout.leftMargin: option.indicator.width + option.spacing
            text: option.text
            font: option.font
            wrapMode: Text.Wrap
        }
        Label {
            Layout.fillWidth: true
            Layout.leftMargin: option.indicator.width + option.spacing
            text: option.about
            visible: text !== ""
            font.bold: false
            font.pixelSize: Math.round(option.font.pixelSize * 0.86)
            color: Colors.dim
            wrapMode: Text.Wrap
        }
    }
    font.bold: true
    background: Rectangle {
        radius: 12
        color: option.checked ? Colors.raised : Colors.panel
        border.width: option.checked || option.visualFocus ? 2 : 1
        border.color: option.checked || option.visualFocus ? Colors.accent : Colors.edge
    }
}
