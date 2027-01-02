pragma Singleton
import QtQuick

// The semantic colours of docs/ui-guidelines.md section 5, as the GUI's
// gui/colors.hpp and the web page's: with the surfaces and text of its palette (the web page's :root, by the same names).
// Dark or light as the system is, or as the operator chose (`appearance`:
// "system", "light", "dark"; Main.qml keeps it), which Main.qml gives the
// Material theme too. error and busyText are text colours (4.5:1 on their
// side); busy and tx are lamp fills under black text; good is a meter fill.
QtObject {
    property string appearance: "system"
    // the parts the system draws (the status bar's icons) too; Unknown is the system's own again
    onAppearanceChanged: Application.styleHints.colorScheme = appearance === "dark" ? Qt.ColorScheme.Dark
                                                            : appearance === "light" ? Qt.ColorScheme.Light : Qt.ColorScheme.Unknown
    readonly property bool dark: appearance === "dark" || (appearance !== "light" && Application.styleHints.colorScheme === Qt.ColorScheme.Dark)

    readonly property color busy: "#e6a01e"
    readonly property color busyText: dark ? "#e6a01e" : "#8f5f00"  // amber as text: the lamp's is 2.2:1 on light
    readonly property color tx: "#f03c3c"
    readonly property color error: dark ? "#ff7a7a" : "#c03030"
    readonly property color good: dark ? "#3cb44b" : "#2e7d32"

    readonly property color bg: dark ? "#120f26" : "#f3f1fa"
    readonly property color panel: dark ? "#1b1736" : "#ffffff"
    readonly property color raised: dark ? "#2a2452" : "#e9e4fa"
    readonly property color line: dark ? "#332c5c" : "#d9d3ec"
    readonly property color edge: dark ? "#8a82b4" : "#7a729c"
    readonly property color text: dark ? "#f0edfb" : "#1d1838"
    readonly property color dim: dark ? "#aba4d0" : "#5f5884"  // 4.5:1 on all three surfaces
    readonly property color accent: dark ? "#a78bfa" : "#6544d0"
    readonly property color primary: dark ? "#7150dc" : "#6544d0"  // under white text
    readonly property color scope: "#0b0b20"  // behind the waterfall and the level, in both
    readonly property color scopeText: "#f0edfb"
}
