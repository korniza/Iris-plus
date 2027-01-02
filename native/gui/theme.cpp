#include "theme.hpp"

#include <QApplication>
#include <QFontMetrics>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QStyleFactory>
#include <QStyleHints>
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
#include <QAccessibilityHints>
#endif

#include <utility>

#include "colors.hpp"

static void init_images() { Q_INIT_RESOURCE(theme); }  // a static library's: nothing else links them in

namespace qrqdelta::gui::theme {

namespace {

QPalette palette(const Colors& c) {
    QPalette p(c.text, c.panel, c.raised, c.line, c.line, c.text, Qt::white, c.bg, c.bg);
    p.setColor(QPalette::Button, c.panel);
    p.setColor(QPalette::AlternateBase, c.panel);
    p.setColor(QPalette::ToolTipBase, c.raised);
    p.setColor(QPalette::ToolTipText, c.text);
    p.setColor(QPalette::PlaceholderText, c.dim);
    p.setColor(QPalette::Highlight, c.primary);
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::Link, c.accent);
    p.setColor(QPalette::LinkVisited, c.accent);
    for (const auto role : {QPalette::Text, QPalette::WindowText, QPalette::ButtonText}) {
        QColor off = c.text;
        off.setAlpha(110);
        p.setColor(QPalette::Disabled, role, off);
    }
    return p;
}

// Sizes from the font, so that a larger system font gets larger controls.
QString sheet(const Colors& c, bool dark, const QFontMetrics& fm) {
    QString s = QStringLiteral(R"(
QToolTip { background: @raised; color: @text; border: 1px solid @edge; padding: 4px; }
#header { background: @panel; border-bottom: 1px solid @line; }
QStatusBar { background: @bg; border-top: 1px solid @line; }
QStatusBar::item { border: 0; }
QLabel[dim="true"] { color: @dim; }
QDialogButtonBox { dialogbuttonbox-buttons-have-icons: 0; }
QPushButton { background: @panel; color: @text; border: 1px solid @edge; border-radius: 8px; padding: 6px 15px; font-weight: 600; }
QPushButton:hover, QPushButton:pressed { background: @raised; }
QPushButton:default { background: @primary; border-color: @primary; color: white; }
QPushButton:focus { border: 2px solid @accent; padding: 5px 14px; }
QPushButton:default:focus { border-color: @text; }
QPushButton:disabled { color: @off; border-color: @line; background: @panel; }
QPushButton::menu-indicator { image: url(:/theme/down-@side.png); subcontrol-position: right center; right: 9px; width: 12px; }
QPushButton[menu="true"] { padding-right: 28px; }
QPushButton[nav="true"] { background: transparent; border: 2px solid transparent; color: @dim; padding: 6px 12px; font-weight: 500; }
QPushButton[nav="true"]:hover { color: @text; }
QPushButton[nav="true"]:checked { background: @raised; color: @text; border-bottom-color: @accent; }
QPushButton[nav="true"]:focus { border-color: @accent; }
QPushButton[big="true"] { padding: 11px 22px; border-radius: 10px; }
QPushButton[big="true"]:focus { padding: 10px 21px; }
QPushButton[big="true"]:default:!disabled { background: @panel; border-color: @edge; color: @text; }
QPushButton[primary="true"]:!disabled { background: @primary; border-color: @primary; color: white; }
QPushButton[big="true"]:default:focus:!disabled { border-color: @accent; }
QPushButton[primary="true"]:focus:!disabled { border-color: @text; }
QPushButton[row="true"] { text-align: left; border: 0; border-bottom: 1px solid @line; border-radius: 0; padding: 11px 18px; }
QPushButton[row="true"]:focus { border: 2px solid @accent; padding: 9px 16px; }
QFrame[card="true"] { background: @panel; border: 1px solid @line; border-radius: 12px; }
QFrame[row="true"] { background: transparent; border: 0; border-bottom: 1px solid @line; border-radius: 0; }
QFrame[row="true"][last="true"], QPushButton[row="true"][last="true"]:!focus { border-bottom: 0; }
QFrame[drop="true"] { border: 2px dashed @edge; border-radius: 12px; }
QLabel[error="true"], QLabel[mark="bad"] { color: @bad; }
QLabel[mark="ok"] { color: @good; }
QRadioButton { spacing: 10px; }
QRadioButton[option="true"] { background: @panel; border: 1px solid @edge; border-radius: 10px; padding: 11px 15px; spacing: 14px; }
QRadioButton[option="true"]:checked { background: @raised; border: 2px solid @accent; padding: 10px 14px; }
QRadioButton[option="true"]:focus { border: 2px solid @text; padding: 10px 14px; }
QRadioButton::indicator { width: 16px; height: 16px; border: 1px solid @edge; border-radius: 9px; background: @bg; }
QRadioButton::indicator:checked { width: 8px; height: 8px; border: 5px solid @accent; }
QRadioButton::indicator:focus { border-color: @accent; }
QProgressBar { background: @raised; border: 1px solid @edge; border-radius: 11px; min-height: 20px; max-height: 20px; }
QProgressBar::chunk { background: @primary; border-radius: 10px; }
QLineEdit, QComboBox, QAbstractSpinBox { background: @bg; color: @text; border: 1px solid @edge; border-radius: 7px; padding: 4px 8px; min-height: @rowpx; selection-background-color: @primary; selection-color: white; }
QLineEdit:focus, QComboBox:focus, QAbstractSpinBox:focus { border: 2px solid @accent; padding: 3px 7px; }
QLineEdit:disabled, QComboBox:disabled, QAbstractSpinBox:disabled { color: @off; border-color: @line; }
QComboBox QLineEdit, QComboBox QLineEdit:focus, QAbstractSpinBox QLineEdit, QAbstractSpinBox QLineEdit:focus { background: transparent; border: 0; padding: 0; min-height: 0; }
QComboBox::drop-down { border: 0; width: 24px; }
QComboBox::down-arrow { image: url(:/theme/down-@side.png); width: 12px; height: 12px; }
QComboBox QAbstractItemView { background: @panel; color: @text; border: 1px solid @edge; selection-background-color: @primary; selection-color: white; outline: 0; }
QAbstractSpinBox::up-button, QAbstractSpinBox::down-button { border: 0; width: 22px; background: transparent; }
QAbstractSpinBox::up-arrow { image: url(:/theme/up-@side.png); width: 10px; height: 10px; }
QAbstractSpinBox::down-arrow { image: url(:/theme/down-@side.png); width: 10px; height: 10px; }
QCheckBox { spacing: 8px; }
QCheckBox::indicator { width: 16px; height: 16px; border: 1px solid @edge; border-radius: 4px; background: @bg; }
QCheckBox::indicator:checked { background: @primary; border-color: @primary; image: url(:/theme/check.png); }
QCheckBox::indicator:focus { border: 2px solid @accent; width: 14px; height: 14px; }
QCheckBox::indicator:disabled { background: @line; border-color: @line; }
QSlider { min-height: 24px; }
QSlider::groove:horizontal { height: 6px; border-radius: 3px; background: @line; }
QSlider::sub-page:horizontal { height: 6px; border-radius: 3px; background: @primary; }
QSlider::handle:horizontal { width: 16px; height: 16px; margin: -6px 0; border-radius: 9px; background: @text; border: 1px solid @edge; }
QSlider::handle:horizontal:focus { border: 2px solid @accent; margin: -7px 0; }
QGroupBox { background: @panel; border: 1px solid @line; border-radius: 10px; margin: 0; padding: @titlepx 8px 6px 8px; font-weight: 600; }
QGroupBox::title { subcontrol-origin: border; subcontrol-position: top left; left: 15px; top: 11px; }
QScrollArea, QScrollArea > QWidget > QWidget, QTabWidget::pane { background: transparent; border: 0; }
QTableWidget { background: @panel; border: 1px solid @line; border-radius: 10px; gridline-color: @line; padding: 1px; }
QTableWidget:focus { border-color: @accent; }
QTableWidget::item { border: 0; border-bottom: 1px solid @line; padding: 0 6px; }
QTableWidget::item:selected { background: @primary; color: white; }
QHeaderView { background: @panel; border: 0; border-top-left-radius: 10px; border-top-right-radius: 10px; }
QHeaderView::section { background: @panel; color: @dim; border: 0; border-bottom: 1px solid @line; padding: 7px 6px; font-weight: 500; }
QHeaderView::section:first { border-top-left-radius: 10px; }
QHeaderView::section:last { border-top-right-radius: 10px; }
QMenu { background: @panel; color: @text; border: 1px solid @edge; padding: 6px 0; }
QMenu::item { padding: 6px 28px 6px 28px; }
QMenu::item:selected { background: @primary; color: white; }
QMenu::item:disabled { color: @off; background: transparent; }
QMenu::separator { height: 1px; background: @line; margin: 5px 0; }
QScrollBar:vertical { width: 12px; background: transparent; margin: 0; }
QScrollBar:horizontal { height: 12px; background: transparent; margin: 0; }
QScrollBar::handle { background: @edge; border-radius: 4px; margin: 2px; min-height: 28px; min-width: 28px; }
QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { background: transparent; border: 0; width: 0; height: 0; }
)");
    QColor off = c.dim;
    off.setAlpha(130);
    const std::pair<const char*, QString> names[] = {
        {"@rowpx", QStringLiteral("%1px").arg(fm.height() + 2)},
        {"@titlepx", QStringLiteral("%1px").arg(fm.height() + 16)},
        {"@side", dark ? QStringLiteral("dark") : QStringLiteral("light")},
        {"@off", off.name(QColor::HexArgb)},
        {"@bad", colors::error(dark).name()},
        {"@good", colors::good(dark).name()},
        {"@bg", c.bg.name()},
        {"@panel", c.panel.name()},
        {"@raised", c.raised.name()},
        {"@line", c.line.name()},
        {"@edge", c.edge.name()},
        {"@text", c.text.name()},
        {"@dim", c.dim.name()},
        {"@accent", c.accent.name()},
        {"@primary", c.primary.name()},
    };
    for (const auto& [name, value] : names) s.replace(QLatin1String(name), value);
    return s;
}

bool high_contrast() {
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    return QGuiApplication::styleHints()->accessibility()->contrastPreference() == Qt::ContrastPreference::HighContrast;
#else
    return false;
#endif
}

void set(QApplication& app, bool dark) {
    const Colors& c = colors(dark);
    app.setPalette(palette(c));
    app.setStyleSheet(sheet(c, dark, QFontMetrics(app.font())));
}

bool themed = false;        // apply() put the theme on (not in high contrast)
bool dark_desktop = false;  // the desktop's palette at the start, where Qt can't tell its colour scheme
Appearance chosen = Appearance::SYSTEM;

bool dark() {
    if (chosen != Appearance::SYSTEM) return chosen == Appearance::DARK;
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    const auto scheme = QGuiApplication::styleHints()->colorScheme();
    if (scheme != Qt::ColorScheme::Unknown) return scheme == Qt::ColorScheme::Dark;
#endif
    return dark_desktop;
}

}  // namespace

const Colors& colors(bool dark) {
    static const Colors DARK{0x120f26, 0x1b1736, 0x2a2452, 0x332c5c, 0x8a82b4, 0xf0edfb, 0xaba4d0, 0xa78bfa, 0x7150dc, 0xe6a01e, 0x2a2452, 0x6b619c, 0xfbbf24, 0xfbbf24};
    static const Colors LIGHT{0xf3f1fa, 0xffffff, 0xe9e4fa, 0xd9d3ec, 0x7a729c, 0x1d1838, 0x5f5884, 0x6544d0, 0x6544d0, 0x8f5f00, 0xe9e4fa, 0x8c82b4, 0xfbbf24, 0x8f5f00};
    return dark ? DARK : LIGHT;
}

const Colors& colors(const QPalette& p) { return colors(colors::dark_background(p)); }

Appearance appearance_from(const QString& saved) {
    if (saved == QLatin1String("light")) return Appearance::LIGHT;
    if (saved == QLatin1String("dark")) return Appearance::DARK;
    return Appearance::SYSTEM;
}

QString appearance_name(Appearance a) {
    switch (a) {
        case Appearance::LIGHT: return QStringLiteral("light");
        case Appearance::DARK: return QStringLiteral("dark");
        default: return QStringLiteral("system");
    }
}

void apply(QApplication& app, Appearance a) {
    init_images();
    if (high_contrast()) return;
    themed = true;
    dark_desktop = colors::dark_background(app.palette());  // read before ours is set
    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, &app, [&app] { set(app, dark()); });
#endif
    choose(a);
}

void choose(Appearance a) {
    if (!themed) return;
    const QString forced = qEnvironmentVariable("QRQDELTA_GUI_THEME");
    chosen = forced.isEmpty() ? a : appearance_from(forced);
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    // the parts the system draws (the title bar, file dialogs) too; Unknown is the system's own again
    QGuiApplication::styleHints()->setColorScheme(chosen == Appearance::SYSTEM  ? Qt::ColorScheme::Unknown
                                                  : chosen == Appearance::DARK ? Qt::ColorScheme::Dark
                                                                               : Qt::ColorScheme::Light);
#endif
    set(*qApp, dark());
}

QIcon icon(const QString& name, const Colors& c) {
    const auto tinted = [&](const QColor& colour) {
        QPixmap p(QStringLiteral(":/theme/%1@2x.png").arg(name));
        QPainter painter(&p);
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.fillRect(QRectF(QPointF(0, 0), p.deviceIndependentSize()), colour);
        painter.end();
        return p;
    };
    QIcon i;
    i.addPixmap(tinted(c.dim), QIcon::Normal, QIcon::Off);
    i.addPixmap(tinted(c.accent), QIcon::Normal, QIcon::On);
    return i;
}

}  // namespace qrqdelta::gui::theme
