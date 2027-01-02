#include "setup_wizard.hpp"

#include <QButtonGroup>
#include <QFrame>
#include <QGridLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSettings>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <exception>
#include <stdexcept>
#include <utility>

#include "app/files.hpp"
#include "app/language.hpp"
#include "app/settings.hpp"
#include "app/station.hpp"
#include "generated/config.hpp"
#include "settings_dialog.hpp"
#include "widgets.hpp"

namespace qrqdelta::gui {

namespace {
constexpr double KEY_S = 2.0;  // long enough to look at the radio
constexpr int POLL_MS = 200;
constexpr auto LISTEN = std::chrono::seconds(3);  // the loudest in this long is the level shown

// A line of the test: its mark, what it is, and how it went.
struct Line {
    QHBoxLayout* row;
    QLabel *mark, *text, *note;
};
Line line(QVBoxLayout* rows, const char* name, const QString& text, const QString& note) {
    auto* f = new QFrame;
    f->setProperty("row", true);
    auto* row = new QHBoxLayout(f);
    row->setContentsMargins(16, 10, 12, 10);
    Line l{row, words({}, (QByteArray(name) + "_mark").constData()), words(text, (QByteArray(name) + "_text").constData()), dim_words(note, (QByteArray(name) + "_note").constData())};
    l.mark->setWordWrap(false);
    l.mark->setMinimumWidth(22);
    scale_font(l.text, 1.0, true);
    row->addWidget(l.mark);
    auto* v = new QVBoxLayout;
    v->setSpacing(0);
    v->addWidget(l.text);
    v->addWidget(l.note);
    row->addLayout(v, 1);
    rows->addWidget(f);
    return l;
}
}  // namespace

SetupWizard::SetupWizard(QSettings& store, Window window, Step step, QWidget* parent)
    : QWidget(parent), find_cable([] { return app::find_cable(); }), store_(store), window_(std::move(window)), step_(step), opened_at_test_(step == TEST) {
    setObjectName(QStringLiteral("setup"));
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    language_ = app::language();
    const app::Args a = load_settings(store_);
    call_ = QString::fromStdString(a.mycall.value_or(""));
    name_ = store_.value(QLatin1String(app::NAME_KEY)).toString();
    radio_ = store_.value(QLatin1String(app::RADIO_KEY), QLatin1String(app::radio_kinds().front().id)).toString();
    flat_ = a.tx_path == "flat";
    timer_ = new QTimer(this);
    timer_->setInterval(POLL_MS);
    connect(timer_, &QTimer::timeout, this, &SetupWizard::poll_test);
    show_step(step);
}

void SetupWizard::show_step(Step s) {
    step_ = s;
    timer_->stop();
    if (body_) {
        body_->hide();
        body_->deleteLater();
    }
    error_ = nullptr;
    body_ = new QWidget;
    top_ = new QVBoxLayout(body_);
    top_->setContentsMargins(28, 22, 28, 22);
    top_->setSpacing(14);
    auto* at = dim_words(tr("Step %1 of 4").arg(static_cast<int>(s)), "setup_step");
    scale_font(at, 0.85);
    top_->addWidget(at);
    switch (s) {
        case LANGUAGE: build_language(); break;
        case CALL: build_call(); break;
        case RADIO: build_radio(); break;
        case TEST: build_test(); break;
    }
    layout()->addWidget(body_);
}

// Back and Next, under everything else.
void SetupWizard::foot(const QString& next, bool back, bool primary) {
    top_->addStretch();
    auto* row = new QHBoxLayout;
    if (back) {
        auto* b = big_button(tr("&Back"), "setup_back");
        connect(b, &QPushButton::clicked, this, [this] { show_step(static_cast<Step>(step_ - 1)); });
        row->addWidget(b);
    }
    row->addStretch();
    next_ = big_button(next, "setup_next", primary);
    connect(next_, &QPushButton::clicked, this, &SetupWizard::next);
    row->addWidget(next_);
    top_->addLayout(row);
}

static QLabel* title(const QString& text) {
    auto* l = words(text, "setup_title");
    scale_font(l, 1.5, true);
    return l;
}

// English first and chosen; each language in its own words, so that whoever reads only that one finds it.
void SetupWizard::build_language() {
    top_->addWidget(title(tr("Choose your language")));
    auto* area = new QScrollArea;
    area->setWidgetResizable(true);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* inside = new QWidget;
    auto* rows = new QVBoxLayout(inside);
    rows->setContentsMargins(0, 0, 8, 0);
    rows->setSpacing(10);
    auto* group = new QButtonGroup(body_);
    for (const app::Language& l : app::languages()) {
        auto* r = option(l.name, l.name == l.english ? QString() : l.english, ("language_" + l.code.toUtf8()).constData());
        r->setChecked(l.code == language_);
        group->addButton(r);
        rows->addWidget(r);
        connect(r, &QRadioButton::clicked, this, [this, code = l.code] {
            if (code == language_) return;
            language_ = code;
            app::set_language(code);
            show_step(LANGUAGE);  // in it
            if (auto* chosen = body_->findChild<QRadioButton*>(QStringLiteral("language_") + code)) chosen->setFocus();
        });
    }
    rows->addStretch();
    area->setWidget(inside);
    top_->addWidget(area, 1);
    auto* later = dim_words(tr("You can change it later in Settings."));
    top_->addWidget(later);
    foot(tr("&Next"), false);
    next_->setFocus();
}

void SetupWizard::build_call() {
    top_->addWidget(title(tr("What is your callsign?")));
    const auto field = [&](const QString& label, const char* name, const QString& value) {
        auto* l = new QLabel(label);
    scale_font(l, SIMPLE_TEXT);
        auto* e = new QLineEdit(value);
    scale_font(e, SIMPLE_TEXT);
        e->setObjectName(QLatin1String(name));
        scale_font(e, 1.25, true);
        l->setBuddy(e);
        top_->addWidget(l);
        top_->addWidget(e);
        connect(e, &QLineEdit::returnPressed, this, &SetupWizard::next);
        return e;
    };
    auto* call = field(tr("&Callsign"), "setup_call", call_);
    connect(call, &QLineEdit::textEdited, this, [this, call](const QString& t) {
        const int at = call->cursorPosition();
        call->setText(t.toUpper());
        call->setCursorPosition(at);
        call_ = t.trimmed().toUpper();
        error_->hide();
    });
    error_ = words({}, "setup_error");
    error_->setProperty("error", true);
    error_->hide();
    top_->addWidget(error_);
    connect(field(tr("Your na&me (optional)"), "setup_name", name_), &QLineEdit::textEdited, this, [this](const QString& t) { name_ = t.simplified(); });
    top_->addWidget(dim_words(tr("Your callsign is sent on the air with every contact.")));
    foot(tr("&Next"), true);
    call->setFocus();
}

void SetupWizard::build_radio() {
    top_->addWidget(title(tr("Which radio do you have?")));
    auto* grid = new QGridLayout;
    grid->setSpacing(10);
    auto* group = new QButtonGroup(body_);
    auto* sockets = new QWidget;
    auto* sockets_row = new QVBoxLayout(sockets);
    sockets_row->setContentsMargins(0, 0, 0, 0);
    int n = 0;
    for (const auto& v : app::radios_view()) {
        const QString id = v[QStringLiteral("id")].toString();
        auto* r = option(v[QStringLiteral("name")].toString(), v[QStringLiteral("note")].toString(), ("radio_" + id.toUtf8()).constData());
        r->setChecked(id == radio_);
        group->addButton(r);
        grid->addWidget(r, n / 2, n % 2);
        ++n;
        const bool both = v[QStringLiteral("sockets")].toBool();
        if (id == radio_) sockets->setVisible(both);
        connect(r, &QRadioButton::clicked, this, [this, id, both, sockets] {
            radio_ = id;
            sockets->setVisible(both);
        });
    }
    top_->addLayout(grid);
    sockets_row->addWidget(words(tr("Where is the cable plugged into the radio?")));
    auto* which = new QButtonGroup(body_);
    for (const bool flat : {false, true}) {
        auto* r = new QRadioButton(flat ? tr("9600 or data port") : tr("Microphone socket"));
        r->setObjectName(flat ? QStringLiteral("socket_flat") : QStringLiteral("socket_mic"));
        r->setChecked(flat == flat_);
        which->addButton(r);
        sockets_row->addWidget(r);
        connect(r, &QRadioButton::clicked, this, [this, flat] { flat_ = flat; });
    }
    top_->addWidget(sockets);
    auto* c = card();
    auto* in = new QHBoxLayout(c);
    in->setContentsMargins(16, 12, 12, 12);
    auto* text = new QVBoxLayout;
    text->setSpacing(0);
    cable_text_ = words({}, "cable_text");
    scale_font(cable_text_, 1.0, true);
    cable_note_ = dim_words({}, "cable_note");
    text->addWidget(cable_text_);
    text->addWidget(cable_note_);
    in->addLayout(text, 1);
    auto* look = new QPushButton(tr("&Look again"));
    scale_font(look, SIMPLE_TEXT);
    look->setObjectName(QStringLiteral("cable_look"));
    connect(look, &QPushButton::clicked, this, &SetupWizard::look_for_cable);
    in->addWidget(look);
    top_->addWidget(c);
    foot(tr("&Next"), true);
    next_->setFocus();
    look_for_cable();
}

void SetupWizard::look_for_cable() {
    cable_ = find_cable();
    const QJsonObject v = app::cable_view(cable_);
    cable_text_->setProperty("mark", cable_ ? QStringLiteral("ok") : QString());
    cable_text_->style()->unpolish(cable_text_);
    cable_text_->style()->polish(cable_text_);
    cable_text_->setText((cable_ ? QString(QChar(0x2713)) + QLatin1Char(' ') : QString()) + v[QStringLiteral("text")].toString());
    cable_note_->setText(v[QStringLiteral("note")].toString());
}

void SetupWizard::build_test() {
    top_->addWidget(title(tr("Test the radio")));
    auto* c = card();
    auto* rows = new QVBoxLayout(c);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setSpacing(0);
    if (!cable_) cable_ = find_cable();
    const QJsonObject v = app::cable_view(cable_);
    const Line cable = line(rows, "test_cable", tr("Cable"), v[QStringLiteral("name")].toString());
    set_mark(cable.mark, cable_ ? QStringLiteral("ok") : QStringLiteral("bad"));
    const Line sound = line(rows, "test_sound", tr("Sound from the radio"), tr("Listening\xE2\x80\xA6"));
    sound_mark_ = sound.mark;
    sound_text_ = sound.note;
    const Line light = line(rows, "test_light", QString(), QString());
    light_mark_ = light.mark;
    light_text_ = light.text;
    light_note_ = light.note;
    yes_ = new QPushButton(tr("&Yes"));
    scale_font(yes_, SIMPLE_TEXT);
    yes_->setObjectName(QStringLiteral("light_yes"));
    no_ = new QPushButton(tr("N&o"));
    scale_font(no_, SIMPLE_TEXT);
    no_->setObjectName(QStringLiteral("light_no"));
    connect(yes_, &QPushButton::clicked, this, [this] { answered(true); });
    connect(no_, &QPushButton::clicked, this, [this] { answered(false); });
    mark_last(rows);
    light.row->addWidget(yes_);
    light.row->addWidget(no_);
    top_->addWidget(c);
    auto* row = new QHBoxLayout;
    again_ = big_button(tr("&Test again"), "test_again");
    connect(again_, &QPushButton::clicked, this, &SetupWizard::test);
    row->addWidget(again_);
    row->addStretch();
    top_->addLayout(row);
    foot(tr("&Finish"), !opened_at_test_, false);
    peaks_.clear();
    light_text_->setText(tr("Transmission"));
    light_note_->setText(tr("The radio will transmit for 2 seconds. Choose a free frequency, then press Test."));
    set_mark(light_mark_, QStringLiteral("?"));
    yes_->hide();
    no_->hide();
    again_->setText(tr("&Test"));  // the first time is the operator's to choose: it goes on the air
    again_->setDefault(true);
    again_->setFocus();
    timer_->start();
}

void SetupWizard::test() {
    yes_->hide();
    no_->hide();
    set_mark(light_mark_, QStringLiteral("?"));
    light_text_->setText(tr("Look at the radio: it is transmitting now"));
    light_note_->setText(QString());
    app::Station* s = window_.station();
    try {
        if (!s || !s->running()) throw std::runtime_error(tr("the modem isn't running").toStdString());
        if (!s->rig_open()) throw std::runtime_error(tr("the PTT port can't be opened").toStdString());
        keyed_ = s->test_ptt(KEY_S);
        again_->setEnabled(false);
    } catch (const std::exception& e) {
        set_mark(light_mark_, QStringLiteral("bad"));
        light_text_->setText(tr("The radio can't be made to transmit"));
        light_note_->setText(QString::fromUtf8(e.what()));
    }
}

void SetupWizard::poll_test() {
    app::Station* s = window_.station();
    const auto now = std::chrono::steady_clock::now();
    if (s && s->running() && !s->ptt()) {
        std::uint64_t total = 0;
        bool tx = false;
        double peak = 0;
        for (const double x : s->input_tail(config::FS / 10, &total, &tx)) peak = std::max(peak, std::abs(x));
        if (!tx) peaks_.push_back({now, peak});
    }
    while (!peaks_.empty() && now - peaks_.front().first > LISTEN) peaks_.pop_front();
    if (!s || !s->running()) {
        set_mark(sound_mark_, QStringLiteral("bad"));
        sound_text_->setText(tr("The modem isn't running. Choose the sound card in Settings."));
    } else if (!peaks_.empty()) {
        double loudest = 0;
        for (const auto& p : peaks_) loudest = std::max(loudest, p.second);
        const QJsonObject v = app::sound_view(loudest);
        set_mark(sound_mark_, v[QStringLiteral("ok")].toBool() ? QStringLiteral("ok") : QStringLiteral("bad"));
        const QString note = v[QStringLiteral("note")].toString();
        sound_text_->setText(note.isEmpty() ? v[QStringLiteral("text")].toString() : app::text("%1. %2").arg(v[QStringLiteral("text")].toString(), note));
    }
    if (!keyed_.valid() || keyed_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    again_->setEnabled(true);
    again_->setText(tr("&Test again"));
    try {
        keyed_.get();
        light_text_->setText(tr("Did the red light on the radio come on?"));
        light_note_->setText(tr("The radio transmitted for 2 seconds."));
        yes_->show();
        no_->show();
        yes_->setFocus();
    } catch (const std::exception& e) {
        set_mark(light_mark_, QStringLiteral("bad"));
        light_text_->setText(tr("The radio can't be made to transmit"));
        light_note_->setText(QString::fromUtf8(e.what()));
    }
}

void SetupWizard::answered(bool lit) {
    yes_->hide();
    no_->hide();
    set_mark(light_mark_, lit ? QStringLiteral("ok") : QStringLiteral("bad"));
    light_text_->setText(lit ? tr("The radio transmits") : tr("The radio didn't transmit"));
    light_note_->setText(lit ? QString() : tr("Check that the cable is pushed all the way into the radio, and that the radio may transmit on this channel. Then test again."));
    again_->setDefault(!lit);
    next_->setDefault(lit);
    (lit ? next_ : again_)->setFocus();
}

void SetupWizard::next() {
    switch (step_) {
        case LANGUAGE:
            if (store_.value(QLatin1String(app::LANGUAGE_KEY), QStringLiteral("en")).toString() != language_) {
                store_.setValue(QLatin1String(app::LANGUAGE_KEY), language_);
                step_ = CALL;
                if (window_.language_changed) return window_.language_changed();  // and comes back at the next step
            }
            return show_step(CALL);
        case CALL: {
            if (!app::Files::is_call(call_)) {
                error_->setText(call_.isEmpty() ? tr("Type your callsign.") : tr("%1 isn't a callsign.").arg(call_));
                error_->show();
                return;
            }
            app::Args a = load_settings(store_);
            a.mycall = call_.toStdString();
            save_settings(store_, a);
            store_.setValue(QLatin1String(app::NAME_KEY), name_);
            return show_step(RADIO);
        }
        case RADIO: {
            const app::Args a = app::set_radio(load_settings(store_), radio_.toStdString(), flat_, cable_);
            save_settings(store_, a);
            store_.setValue(QLatin1String(app::RADIO_KEY), radio_);
            window_.apply(a);
            return show_step(TEST);
        }
        case TEST:
            store_.setValue(QLatin1String(app::SETUP_KEY), true);
            return window_.done();
    }
}

}  // namespace qrqdelta::gui
