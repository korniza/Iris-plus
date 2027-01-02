// The look of docs/ui-guidelines.md section 5 on Qt Widgets: Fusion, a palette
// and a style sheet, light or dark as the system is, and changing with it. A
// system in high contrast keeps its own style and colours: the theme isn't
// applied. The widgets that paint themselves (the waterfall, the constellation,
// the mode ladder) take their colours from colors() whatever the style.
#pragma once

#include <QColor>
#include <QIcon>

class QApplication;
class QPalette;
class QString;

namespace data2g::gui::theme {

// The web page's :root variables (web/index.html), by the same names.
struct Colors {
    QColor bg, panel, raised, line, edge, text, dim, accent, primary, warn, rung, rung_edge, now, now_edge;
};
const Colors& colors(bool dark);
const Colors& colors(const QPalette& p);  // by its window colour

inline QColor scope() { return QColor(0x0b, 0x0b, 0x20); }  // behind the waterfall, the constellation and the monitor, in both

// Once, before the first window. DATA2G_GUI_THEME=dark or light in the environment picks one (screenshots, tests).
void apply(QApplication& app);

// A white icon of theme/theme.qrc, for a checkable button: `dim`, and `accent` while it is checked.
QIcon icon(const QString& name, const Colors& c);

}  // namespace data2g::gui::theme
