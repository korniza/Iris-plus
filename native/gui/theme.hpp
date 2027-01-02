// The look of docs/ui-guidelines.md section 5 on Qt Widgets: Fusion, a palette
// and a style sheet, light or dark as the system is, and changing with it, or as
// the operator chose (Appearance). A
// system in high contrast keeps its own style and colours: the theme isn't
// applied. The widgets that paint themselves (the waterfall, the constellation,
// the mode ladder) take their colours from colors() whatever the style.
#pragma once

#include <QColor>
#include <QIcon>
#include <QString>

class QApplication;
class QPalette;

namespace qrqdelta::gui::theme {

// The web page's :root variables (web/index.html), by the same names.
struct Colors {
    QColor bg, panel, raised, line, edge, text, dim, accent, primary, warn, rung, rung_edge, now, now_edge;
};
const Colors& colors(bool dark);
const Colors& colors(const QPalette& p);  // by its window colour

inline QColor scope() { return QColor(0x0b, 0x0b, 0x20); }  // behind the waterfall, the constellation and the monitor, in both

// The operator's choice: the system's light or dark, or one of them always. Saved as "system", "light", "dark".
enum class Appearance { SYSTEM, LIGHT, DARK };
Appearance appearance_from(const QString& saved);  // anything else: SYSTEM, the default
QString appearance_name(Appearance a);

// Once, before the first window. QRQDELTA_GUI_THEME=dark or light in the environment picks one, over `a` (screenshots, tests).
void apply(QApplication& app, Appearance a = Appearance::SYSTEM);
void choose(Appearance a);  // another one from now on, in the open windows too

// A white icon of theme/theme.qrc, for a checkable button: `dim`, and `accent` while it is checked.
QIcon icon(const QString& name, const Colors& c);

}  // namespace qrqdelta::gui::theme
