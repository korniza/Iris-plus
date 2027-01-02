// Pieces the big, simple pages share (files_page.hpp, setup_wizard.hpp): text
// a third larger than the rest of the window, one thing at a time.
#pragma once

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QString>
#include <QStyle>
#include <QVBoxLayout>
#include <QWidget>

namespace qrqdelta::gui {

inline constexpr double SIMPLE_TEXT = 1.3;  // of the window's font

inline void scale_font(QWidget* w, double by, bool bold = false) {
    QFont f = w->font();
    f.setPointSizeF(f.pointSizeF() * by);
    if (bold) f.setWeight(QFont::DemiBold);
    w->setFont(f);
}

inline QLabel* words(const QString& text, const char* name = nullptr) {
    auto* l = new QLabel(text);
    l->setWordWrap(true);
    scale_font(l, SIMPLE_TEXT);
    l->setTextFormat(Qt::PlainText);  // a name or a file's from another station, never markup
    if (name) l->setObjectName(QLatin1String(name));
    return l;
}

inline QLabel* dim_words(const QString& text, const char* name = nullptr) {
    auto* l = words(text, name);
    l->setProperty("dim", true);  // theme.cpp's style sheet, as the rest here
    return l;
}

inline QPushButton* big_button(const QString& text, const char* name, bool primary = false) {
    auto* b = new QPushButton(text);
    b->setObjectName(QLatin1String(name));
    scale_font(b, SIMPLE_TEXT);
    b->setProperty("big", true);
    b->setAutoDefault(true);  // Enter presses the one with the focus
    b->setDefault(primary);
    b->setProperty("primary", primary);  // Qt makes the one with the focus the default: not a reason to fill it
    return b;
}

inline QFrame* card() {
    auto* f = new QFrame;
    f->setProperty("card", true);
    return f;
}

// A choice on a card of its own: its name over a line about it, and all of it is the button.
class Option : public QRadioButton {
public:
    Option(const QString& name, const QString& about) {
        setProperty("option", true);
        setAccessibleName(name);
        setAccessibleDescription(about);
        auto* line = new QHBoxLayout(this);
        line->setContentsMargins(14, 11, 14, 11);
        line->addSpacing(INDICATOR);
        auto* text = new QVBoxLayout;
        text->setSpacing(0);
        name_ = words(name);
        scale_font(name_, 1.0, true);
        text->addWidget(name_);
        if (!about.isEmpty()) text->addWidget(dim_words(about));
        line->addLayout(text, 1);
        for (QLabel* l : findChildren<QLabel*>()) l->setAttribute(Qt::WA_TransparentForMouseEvents);
    }
    QString name() const { return name_->text(); }
    QSize sizeHint() const override { return layout()->sizeHint(); }
    QSize minimumSizeHint() const override { return layout()->minimumSize(); }

protected:
    bool hitButton(const QPoint& at) const override { return rect().contains(at); }

private:
    static constexpr int INDICATOR = 36;  // theme.cpp's, with its spacing
    QLabel* name_;
};

inline QRadioButton* option(const QString& name, const QString& about, const char* object) {
    auto* r = new Option(name, about);
    r->setObjectName(QLatin1String(object));
    return r;
}

inline void clear_layout(QLayout* l) {
    while (QLayoutItem* i = l->takeAt(0)) {
        if (i->widget()) {
            i->widget()->hide();
            i->widget()->deleteLater();
        }
        if (i->layout()) clear_layout(i->layout());
        delete i;
    }
}

// A card's last row has the card's own edge under it.
inline void mark_last(const QVBoxLayout* rows) {
    if (QLayoutItem* i = rows->itemAt(rows->count() - 1); i && i->widget()) i->widget()->setProperty("last", true);
}

// A heading's mark, beside it: "ok" a tick, "bad" an exclamation mark, in their colours. The words say it too.
inline void set_mark(QLabel* l, const QString& mark) {
    l->setText(mark == QLatin1String("ok") ? QString(QChar(0x2713)) : mark == QLatin1String("bad") ? QStringLiteral("!") : mark);
    l->setVisible(!mark.isEmpty());
    if (l->property("mark").toString() == mark) return;
    l->setProperty("mark", mark);
    l->style()->unpolish(l);
    l->style()->polish(l);
}

}  // namespace qrqdelta::gui
