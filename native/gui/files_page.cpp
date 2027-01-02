#include "files_page.hpp"

#include <QButtonGroup>
#include <QCheckBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QJsonArray>
#include <QLineEdit>
#include <QMessageBox>
#include <QMimeData>
#include <QProgressBar>
#include <QScrollArea>
#include <QUrl>

#include <algorithm>
#include <utility>

#include "app/files_view.hpp"
#include "app/language.hpp"
#include "app/photo.hpp"
#include "widgets.hpp"

namespace qrqdelta::gui {

namespace {

constexpr qint64 MAX_PHOTO = 100 << 20;  // read to be shrunk: bigger than any camera's

// A column of rows that scrolls when there are many, on a card.
QScrollArea* list(QVBoxLayout*& rows, const char* name) {
    auto* inside = card();
    rows = new QVBoxLayout(inside);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setSpacing(0);
    auto* holder = new QWidget;
    auto* h = new QVBoxLayout(holder);
    h->setContentsMargins(0, 0, 0, 0);
    h->addWidget(inside);
    h->addStretch();
    auto* area = new QScrollArea;
    area->setObjectName(QLatin1String(name));
    area->setWidgetResizable(true);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setWidget(holder);
    return area;
}

QVBoxLayout* pane(QWidget* w) {
    auto* top = new QVBoxLayout(w);
    top->setContentsMargins(28, 22, 28, 22);
    top->setSpacing(14);
    return top;
}

QLabel* heading(const char* name) {
    auto* l = words({}, name);
    scale_font(l, 1.5, true);
    return l;
}

// A row: its heading over a line about it, and the buttons at its end.
struct Row {
    QFrame* frame;
    QLabel *title, *dot, *about;
    QHBoxLayout* line;
};
Row row(const QString& title) {
    Row r{new QFrame, words(title, "row_title"), words(QString(QChar(0x25CF)), "row_dot"), dim_words({}, "row_about"), nullptr};
    r.frame->setProperty("row", true);
    r.line = new QHBoxLayout(r.frame);
    r.line->setContentsMargins(16, 9, 12, 9);
    auto* text = new QVBoxLayout;
    text->setSpacing(0);
    scale_font(r.title, 1.0, true);
    text->addWidget(r.title);
    auto* under = new QHBoxLayout;
    r.dot->setWordWrap(false);
    r.dot->setProperty("mark", "ok");
    r.dot->hide();
    under->setSpacing(5);
    under->addWidget(r.dot);
    under->addWidget(r.about, 1);
    text->addLayout(under);
    r.line->addLayout(text, 1);
    return r;
}

QString with_call(const QJsonObject& s) {
    const QString name = s[QStringLiteral("name")].toString(), call = s[QStringLiteral("call")].toString();
    return name.isEmpty() ? call : app::text("%1, %2").arg(name, call);
}

}  // namespace

FilesPage::FilesPage(app::Files& files, QWidget* parent) : QStackedWidget(parent), files_(files) {
    setObjectName(QStringLiteral("files"));
    setAcceptDrops(true);
    // in Pane's order
    addWidget(build_home());
    addWidget(build_who());
    addWidget(build_confirm());
    addWidget(build_transfer());
    addWidget(build_received());
    refresh({});
}

QWidget* FilesPage::build_home() {
    auto* w = new QWidget;
    auto* top = pane(w);
    title_ = heading("files_title");
    hint_ = words({}, "files_hint");
    top->addWidget(title_);
    top->addWidget(hint_);
    auto* drop = new QFrame;
    drop->setProperty("drop", true);
    auto* d = new QVBoxLayout(drop);
    d->setContentsMargins(16, 14, 16, 10);
    send_ = big_button(tr("&Send file\xE2\x80\xA6"), "send_file", true);
    scale_font(send_, 1.25);
    connect(send_, &QPushButton::clicked, this, [this] { choose_file({}); });
    d->addWidget(send_);
    auto* or_drop = dim_words(tr("or drop a file here"));
    or_drop->setAlignment(Qt::AlignCenter);
    d->addWidget(or_drop);
    top->addWidget(drop);
    no_stations_ = dim_words(tr("Stations appear here by themselves when your radio hears them. You can also add a contact."), "no_stations");
    top->addWidget(no_stations_);
    top->addWidget(list(stations_, "stations"), 1);
    auto* foot = new QHBoxLayout;
    auto* add = big_button(tr("&Add contact\xE2\x80\xA6"), "add_contact");
    connect(add, &QPushButton::clicked, this, [this] { edit_contact({}); });
    received_button_ = big_button(tr("&Received files"), "received_files");
    connect(received_button_, &QPushButton::clicked, this, &FilesPage::show_received);
    foot->addWidget(add);
    foot->addStretch();
    foot->addWidget(received_button_);
    top->addLayout(foot);
    return w;
}

QWidget* FilesPage::build_who() {
    auto* w = new QWidget;
    auto* top = pane(w);
    auto* title = heading("who_title");
    title->setText(tr("Who is it for?"));
    top->addWidget(title);
    top->addWidget(list(who_list_, "who"), 1);
    auto* label = new QLabel(tr("Another station's &callsign"));
            scale_font(label, SIMPLE_TEXT);
    who_call_ = new QLineEdit;
            scale_font(who_call_, SIMPLE_TEXT);
    who_call_->setObjectName(QStringLiteral("who_call"));
    label->setBuddy(who_call_);
    who_error_ = words({}, "who_error");
    who_error_->setProperty("error", true);
    top->addWidget(label);
    top->addWidget(who_call_);
    top->addWidget(who_error_);
    auto* foot = new QHBoxLayout;
    auto* cancel = big_button(tr("Cancel"), "who_cancel");
    connect(cancel, &QPushButton::clicked, this, &FilesPage::home);
    auto* next = big_button(tr("&Next"), "who_next");
    const auto typed = [this] {
        const QString call = who_call_->text().trimmed().toUpper();
        if (app::Files::is_call(call)) return to(call);
        who_error_->setText(call.isEmpty() ? tr("Choose a station above, or type its callsign.") : tr("%1 isn't a callsign.").arg(call));
        who_error_->show();
        who_call_->setFocus();
    };
    connect(next, &QPushButton::clicked, this, typed);
    connect(who_call_, &QLineEdit::returnPressed, this, typed);
    foot->addWidget(cancel);
    foot->addStretch();
    foot->addWidget(next);
    top->addLayout(foot);
    return w;
}

QWidget* FilesPage::build_confirm() {
    auto* w = new QWidget;
    auto* top = pane(w);
    confirm_title_ = heading("confirm_title");
    top->addWidget(confirm_title_);
    auto* c = card();
    auto* in = new QVBoxLayout(c);
    in->setContentsMargins(16, 12, 16, 12);
    confirm_name_ = words({}, "confirm_name");
    scale_font(confirm_name_, 1.0, true);
    confirm_about_ = dim_words({}, "confirm_about");
    in->addWidget(confirm_name_);
    in->addWidget(confirm_about_);
    top->addWidget(c);
    confirm_choices_ = new QVBoxLayout;
    confirm_choices_->setSpacing(10);
    top->addLayout(confirm_choices_);
    confirm_refused_ = words({}, "confirm_refused");
    confirm_refused_->setProperty("error", true);
    top->addWidget(confirm_refused_);
    confirm_warning_ = dim_words({}, "confirm_warning");
    top->addWidget(confirm_warning_);
    top->addStretch();
    auto* foot = new QHBoxLayout;
    auto* cancel = big_button(tr("Cancel"), "confirm_cancel");
    connect(cancel, &QPushButton::clicked, this, &FilesPage::home);
    confirm_send_ = big_button(tr("&Send"), "confirm_send", true);
    connect(confirm_send_, &QPushButton::clicked, this, &FilesPage::send);
    foot->addWidget(cancel);
    foot->addStretch();
    foot->addWidget(confirm_send_);
    top->addLayout(foot);
    return w;
}

QWidget* FilesPage::build_transfer() {
    auto* w = new QWidget;
    auto* top = pane(w);
    auto* head = new QHBoxLayout;
    t_mark_ = heading("transfer_mark");
    t_mark_->setWordWrap(false);
    t_title_ = heading("transfer_title");
    head->addWidget(t_mark_);
    head->addWidget(t_title_, 1);
    top->addLayout(head);
    t_file_ = words({}, "transfer_file");
    scale_font(t_file_, 1.0, true);
    t_about_ = dim_words({}, "transfer_about");
    auto* names = new QVBoxLayout;
    names->setSpacing(0);
    names->addWidget(t_file_);
    names->addWidget(t_about_);
    top->addLayout(names);
    t_percent_ = words({}, "transfer_percent");
    scale_font(t_percent_, 3.0, true);
    top->addWidget(t_percent_);
    t_bar_ = new QProgressBar;
    t_bar_->setObjectName(QStringLiteral("transfer_bar"));
    t_bar_->setTextVisible(false);
    top->addWidget(t_bar_);
    t_left_ = words({}, "transfer_left");
    scale_font(t_left_, 1.15);
    top->addWidget(t_left_);
    t_notes_ = words({}, "transfer_notes");
    top->addWidget(t_notes_);
    t_checks_ = card();
    t_checks_rows_ = new QVBoxLayout(t_checks_);
    t_checks_rows_->setContentsMargins(0, 0, 0, 0);
    t_checks_rows_->setSpacing(0);
    top->addWidget(t_checks_);
    t_add_ = new QCheckBox;
            scale_font(t_add_, SIMPLE_TEXT);
    t_add_->setObjectName(QStringLiteral("transfer_add"));
    top->addWidget(t_add_);
    top->addStretch();

    auto* foot = new QHBoxLayout;
    const auto button = [&](const QString& text, const char* name, auto&& act, bool primary = false) {
        auto* b = big_button(text, name, primary);
        connect(b, &QPushButton::clicked, this, act);
        foot->addWidget(b);
        b->hide();  // show_transfer() shows those the step has
        return b;
    };
    const auto dismiss = [this] {
        files_.dismiss();
        refresh(stopped_why_);
    };
    t_refuse_ = button(tr("Re&fuse"), "refuse", [this] { files_.answer(false, false); });
    t_another_ = button(tr("&Send another file\xE2\x80\xA6"), "another", [this] {
        files_.dismiss();
        choose_file({});
    });
    t_test_ = button(tr("&Test my radio"), "test_radio", [this] {
        files_.dismiss();
        if (test_radio) test_radio();
    });
    t_folder_ = button(tr("Open &folder"), "transfer_folder", [this] { open_folder(view_[QStringLiteral("path")].toString()); });
    foot->addStretch();
    t_stop_ = button(QString(), "stop", [this] { files_.stop(); });
    t_close_ = button(tr("&Close"), "close", dismiss);
    t_done_ = button(tr("&Done"), "done", dismiss);
    t_open_ = button(tr("&Open"), "transfer_open", [this] { open_file(view_[QStringLiteral("path")].toString(), view_[QStringLiteral("runs")].toBool()); }, true);
    t_receive_ = button(tr("&Receive"), "receive", [this] { files_.answer(true, t_add_->isChecked()); }, true);
    t_again_ = button(QString(), "again", [this] { files_.again(); }, true);
    top->addLayout(foot);
    return w;
}

QWidget* FilesPage::build_received() {
    auto* w = new QWidget;
    auto* top = pane(w);
    auto* title = heading("received_title");
    title->setText(tr("Received files"));
    top->addWidget(title);
    received_none_ = dim_words(tr("No files yet."), "received_none");
    top->addWidget(received_none_);
    top->addWidget(list(received_rows_, "received"), 1);
    auto* foot = new QHBoxLayout;
    auto* back = big_button(tr("&Back"), "received_back");
    connect(back, &QPushButton::clicked, this, &FilesPage::home);
    auto* folder = big_button(tr("Open &folder"), "received_folder");
    connect(folder, &QPushButton::clicked, this, [this] { open_folder(); });
    foot->addWidget(back);
    foot->addStretch();
    foot->addWidget(folder);
    top->addLayout(foot);
    return w;
}

bool FilesPage::asking() const { return view_[QStringLiteral("page")].toString() == QLatin1String("asking"); }

void FilesPage::refresh(const QString& stopped_why) {
    stopped_why_ = stopped_why;
    view_ = app::files_view(files_, stopped_why);
    const QString page = view_[QStringLiteral("page")].toString();
    const bool idle = page == QLatin1String("home");
    title_->setText(idle ? view_[QStringLiteral("title")].toString() : tr("Ready"));
    hint_->setText(view_[QStringLiteral("hint")].toString());
    hint_->setVisible(!hint_->text().isEmpty());
    const bool ready = view_[QStringLiteral("ready")].toBool();
    send_->setEnabled(ready);
    confirm_send_->setEnabled(ready && confirm_refused_->isHidden());
    const int fresh = view_[QStringLiteral("unseen")].toInt();
    received_button_->setText(fresh ? tr("&Received files (%1 new)").arg(fresh) : tr("&Received files"));
    show_stations();
    show_received_rows();
    if (!idle) {
        show_transfer();
        setCurrentIndex(TRANSFER);
    } else if (currentIndex() == TRANSFER) {
        home();
    }
    if (page != page_) {
        page_ = page;
        if (!idle && announce) announce(view_[QStringLiteral("title")].toString());
    }
}

void FilesPage::home() {
    content_.clear();
    small_.clear();
    setCurrentIndex(HOME);
    send_->setFocus();
}

// In place where the stations are the same ones, so that the focus stays on a button while minutes go by.
void FilesPage::show_stations() {
    const QJsonArray all = view_[QStringLiteral("stations")].toArray();
    QStringList calls;
    for (const auto& v : all) calls << v[QStringLiteral("call")].toString() + QLatin1Char(' ') + v[QStringLiteral("name")].toString() + (v[QStringLiteral("saved")].toBool() ? QStringLiteral("+") : QString());
    if (calls != station_calls_) {
        station_calls_ = calls;
        clear_layout(stations_);
        for (const auto& v : all) {
            const QJsonObject s = v.toObject();
            const QString call = s[QStringLiteral("call")].toString(), title = with_call(s);
            Row r = row(title);
            auto* edit = new QPushButton(s[QStringLiteral("saved")].toBool() ? tr("Edit\xE2\x80\xA6") : tr("Add\xE2\x80\xA6"));
            scale_font(edit, SIMPLE_TEXT);
            edit->setObjectName(QStringLiteral("edit_") + call);
            edit->setAccessibleName(s[QStringLiteral("saved")].toBool() ? tr("Edit contact %1").arg(title) : tr("Add %1 to my contacts").arg(title));
            connect(edit, &QPushButton::clicked, this, [this, call] { edit_contact(call); });
            auto* send = new QPushButton(tr("Send file\xE2\x80\xA6"));
            scale_font(send, SIMPLE_TEXT);
            send->setObjectName(QStringLiteral("send_") + call);
            send->setAccessibleName(tr("Send file to %1").arg(title));
            connect(send, &QPushButton::clicked, this, [this, call] { choose_file(call); });
            r.line->addWidget(edit);
            r.line->addWidget(send);
            stations_->addWidget(r.frame);
        }
    }
    mark_last(stations_);
    no_stations_->setVisible(all.isEmpty());
    stations_->parentWidget()->setVisible(!all.isEmpty());
    for (qsizetype i = 0; i < all.size(); ++i) {
        QWidget* w = stations_->itemAt(static_cast<int>(i))->widget();
        const bool on = all[i][QStringLiteral("on")].toBool();
        w->findChild<QLabel*>(QStringLiteral("row_about"))->setText(all[i][QStringLiteral("status")].toString());
        w->findChild<QLabel*>(QStringLiteral("row_dot"))->setVisible(on);
        for (auto* b : w->findChildren<QPushButton*>())
            if (b->objectName().startsWith(QLatin1String("send_"))) b->setEnabled(view_[QStringLiteral("ready")].toBool());
    }
}

void FilesPage::show_received_rows() {
    const QJsonArray all = view_[QStringLiteral("received")].toArray();
    QStringList ids;
    for (const auto& v : all) ids << v[QStringLiteral("path")].toString() + v[QStringLiteral("about")].toString() + (v[QStringLiteral("fresh")].toBool() ? QStringLiteral("*") : QString());
    received_none_->setVisible(all.isEmpty());
    received_rows_->parentWidget()->setVisible(!all.isEmpty());
    if (ids == received_ids_) return;
    received_ids_ = ids;
    clear_layout(received_rows_);
    for (const auto& v : all) {
        const QString name = v[QStringLiteral("name")].toString(), path = v[QStringLiteral("path")].toString();
        const bool runs = v[QStringLiteral("runs")].toBool();
        Row r = row(v[QStringLiteral("fresh")].toBool() ? tr("%1 (new)").arg(name) : name);
        r.about->setText(v[QStringLiteral("about")].toString());
        auto* open = new QPushButton(runs ? tr("Open folder") : tr("Open"));
            scale_font(open, SIMPLE_TEXT);
        open->setAccessibleName(runs ? tr("Open the folder of %1").arg(name) : tr("Open %1").arg(name));
        connect(open, &QPushButton::clicked, this, [this, path, runs] { open_file(path, runs); });
        r.line->addWidget(open);
        received_rows_->addWidget(r.frame);
    }
    mark_last(received_rows_);
}

void FilesPage::show_transfer() {
    const auto at = [&](const char* k) { return view_[QLatin1String(k)].toString(); };
    const QString page = at("page");
    const auto is = [&](const char* p) { return page == QLatin1String(p); };
    const auto put = [](QLabel* l, const QString& s) {
        l->setText(s);
        l->setVisible(!s.isEmpty());
    };
    set_mark(t_mark_, at("mark"));
    put(t_title_, at("title"));
    put(t_file_, at("file"));
    put(t_about_, at("about"));
    const int percent = view_[QStringLiteral("percent")].toInt();
    put(t_percent_, percent < 0 ? QString() : QStringLiteral("%1%").arg(percent));
    t_bar_->setVisible(is("sending") || is("receiving"));
    t_bar_->setRange(0, 100);
    t_bar_->setValue(std::max(percent, 0));
    t_bar_->setAccessibleName(at("title"));
    put(t_left_, at("left"));
    QStringList notes;
    for (const auto& n : view_[QStringLiteral("notes")].toArray()) notes << n.toString();
    put(t_notes_, notes.join(QStringLiteral("\n")));
    const QJsonArray checks = view_[QStringLiteral("checks")].toArray();
    t_checks_->setVisible(!checks.isEmpty());
    if (t_checks_rows_->count() != checks.size()) {
        clear_layout(t_checks_rows_);
        for (qsizetype i = 0; i < checks.size(); ++i) {
            auto* l = words(QStringLiteral("%1. %2").arg(i + 1).arg(checks[i].toString()));
            l->setProperty("row", true);
            l->setContentsMargins(16, 10, 16, 10);
            t_checks_rows_->addWidget(l);
            mark_last(t_checks_rows_);
        }
    }
    t_add_->setText(at("add"));
    t_add_->setVisible(is("asking"));
    if (!is("asking")) t_add_->setChecked(false);
    const bool runs = view_[QStringLiteral("runs")].toBool();
    t_stop_->setText(at("stop"));
    t_stop_->setVisible(!at("stop").isEmpty());
    t_refuse_->setVisible(is("asking"));
    t_receive_->setVisible(is("asking"));
    t_another_->setVisible(is("sent"));
    t_done_->setVisible(is("sent") || is("received"));
    t_done_->setDefault(is("sent") || runs);
    t_open_->setVisible(is("received") && !runs);
    t_folder_->setVisible(is("received"));
    t_test_->setVisible(is("failed") && view_[QStringLiteral("lost")].toBool());
    t_close_->setVisible(is("failed"));
    t_again_->setText(at("again"));
    t_again_->setVisible(!at("again").isEmpty());
}

// -- sending

void FilesPage::choose_file(const QString& call) {
    const QString path = QFileDialog::getOpenFileName(this, tr("Send file"), QString());
    if (!path.isEmpty()) offer(path, call);
}

void FilesPage::offer(const QString& path, const QString& call) {
    QFile f(path);
    const QString name = QFileInfo(path).fileName();
    const qint64 most = app::is_photo(name) ? MAX_PHOTO : app::FileTransfer::MAX_SIZE;
    if (QFileInfo(path).isDir() || !f.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, tr("Send file"), tr("Can't read %1.").arg(name));
        return;
    }
    if (f.size() > most) {
        QMessageBox::warning(this, tr("Send file"), tr("The file is too big. The biggest file that can be sent is %1.").arg(app::size_text(app::FileTransfer::MAX_SIZE)));
        return;
    }
    content_ = f.readAll();
    name_ = name;
    small_ = app::small_photo(name_, content_);
    call_ = call;
    if (call_.isEmpty()) ask_who();
    else confirm();
}

void FilesPage::ask_who() {
    const QJsonArray all = view_[QStringLiteral("stations")].toArray();
    clear_layout(who_list_);
    for (const auto& v : all) {
        const QJsonObject s = v.toObject();
        const QString call = s[QStringLiteral("call")].toString();
        auto* b = new QPushButton(QStringLiteral("%1\n%2").arg(with_call(s), s[QStringLiteral("status")].toString()));
        scale_font(b, SIMPLE_TEXT);
        b->setObjectName(QStringLiteral("to_") + call);
        b->setProperty("row", true);
        b->setAutoDefault(true);
        connect(b, &QPushButton::clicked, this, [this, call] { to(call); });
        who_list_->addWidget(b);
    }
    mark_last(who_list_);
    who_list_->parentWidget()->setVisible(!all.isEmpty());
    who_call_->clear();
    who_error_->hide();
    setCurrentIndex(WHO);
    if (all.isEmpty()) who_call_->setFocus();
    else who_list_->itemAt(0)->widget()->setFocus();
}

void FilesPage::to(const QString& call) {
    call_ = call;
    confirm();
}

void FilesPage::confirm() {
    const QJsonObject v = app::confirm_view(files_, call_, name_, content_.size(), small_.size());
    confirm_title_->setText(v[QStringLiteral("title")].toString());
    confirm_name_->setText(name_);
    confirm_about_->setText(v[QStringLiteral("about")].toString());
    confirm_warning_->setText(v[QStringLiteral("warning")].toString());
    const QString refused = v[QStringLiteral("refused")].toString();
    confirm_refused_->setText(refused);
    confirm_refused_->setVisible(!refused.isEmpty());
    clear_layout(confirm_choices_);
    delete confirm_group_;
    confirm_group_ = new QButtonGroup(this);
    for (const auto& c : v[QStringLiteral("choices")].toArray()) {
        const bool small = c[QStringLiteral("small")].toBool();
        auto* r = option(c[QStringLiteral("text")].toString(), c[QStringLiteral("about")].toString(), small ? "small_photo" : "original");
        confirm_group_->addButton(r, small ? 1 : 0);
        if (confirm_choices_->isEmpty()) r->setChecked(true);
        confirm_choices_->addWidget(r);
    }
    confirm_send_->setEnabled(view_[QStringLiteral("ready")].toBool() && refused.isEmpty());
    setCurrentIndex(CONFIRM);
    confirm_send_->setFocus();
}

void FilesPage::send() {
    const bool small = confirm_group_->checkedId() == 1;
    if (!files_.send(call_, small ? app::small_photo_name(name_) : name_, small ? small_ : content_)) return refresh(stopped_why_);
    content_.clear();
    small_.clear();
    refresh(stopped_why_);
}

void FilesPage::dragEnterEvent(QDragEnterEvent* e) {
    const auto urls = e->mimeData()->urls();
    if (view_[QStringLiteral("ready")].toBool() && urls.size() == 1 && urls.front().isLocalFile()) e->acceptProposedAction();
}

void FilesPage::dropEvent(QDropEvent* e) {
    const auto urls = e->mimeData()->urls();
    if (urls.isEmpty()) return;
    e->acceptProposedAction();
    offer(urls.front().toLocalFile());
}

// -- contacts and received files

void FilesPage::edit_contact(const QString& call) {
    const app::Contact c = files_.contact(call);
    const bool saved = !call.isEmpty() && c.saved;
    QDialog d(this);
    d.setObjectName(QStringLiteral("contact"));
    d.setWindowTitle(saved ? tr("Contact") : tr("Add contact"));
    auto* top = new QVBoxLayout(&d);
    auto* form = new QFormLayout;
    auto* callsign = new QLineEdit(call);
    callsign->setObjectName(QStringLiteral("contact_call"));
    callsign->setReadOnly(!call.isEmpty());
    auto* name = new QLineEdit(c.name);
    name->setObjectName(QStringLiteral("contact_name"));
    form->addRow(tr("&Callsign"), callsign);
    form->addRow(tr("&Name"), name);
    top->addLayout(form);
    auto* error = words({}, "contact_error");
    error->setProperty("error", true);
    error->hide();
    top->addWidget(error);
    auto* note = dim_words(tr("Files from a contact are received without asking you."));
    top->addWidget(note);
    auto* buttons = new QDialogButtonBox;
    buttons->addButton(tr("&Save"), QDialogButtonBox::AcceptRole);
    buttons->addButton(tr("Cancel"), QDialogButtonBox::RejectRole);
    if (saved) {
        auto* remove = buttons->addButton(tr("&Remove"), QDialogButtonBox::DestructiveRole);
        remove->setObjectName(QStringLiteral("contact_remove"));
        connect(remove, &QPushButton::clicked, &d, [&] {
            files_.remove_contact(c.call);
            d.reject();
        });
    }
    top->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &d, [&] {
        if (files_.set_contact(saved ? c.call : callsign->text(), name->text())) return d.accept();
        error->setText(tr("%1 isn't a callsign.").arg(callsign->text().trimmed().toUpper()));
        error->show();
        callsign->setFocus();
    });
    if (!call.isEmpty()) name->setFocus();
    d.exec();
    refresh(stopped_why_);
}

void FilesPage::show_received() {
    setCurrentIndex(RECEIVED);
    received_rows_->parentWidget()->setFocus();
}

void FilesPage::open_file(const QString& path, bool runs) {
    files_.mark_seen(path);
    if (runs) return open_folder(path);
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
        QMessageBox::warning(this, tr("Open"), tr("This computer has no program that opens %1.").arg(QFileInfo(path).fileName()));
}

void FilesPage::open_folder(const QString& path) {
    const QString dir = path.isEmpty() ? files_.received_dir() : QFileInfo(path).absolutePath();
    QDir().mkpath(dir);
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(dir)))
        QMessageBox::warning(this, tr("Open folder"), tr("Can't open the folder:\n%1").arg(QDir::toNativeSeparators(dir)));
}

}  // namespace qrqdelta::gui
