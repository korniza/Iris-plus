// The Files page and the setup wizard (docs/files.md), offscreen: every step
// a transfer goes through as it shows, in English and in Greek, and what the
// buttons do. The other station is made of the bytes it would send.
//   test_files_page DIR    saves a picture of each, for the docs and for a look

#include <QApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QTcpServer>
#include <QTemporaryDir>

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "app/language.hpp"
#include "app/photo.hpp"
#include "app/radio_setup.hpp"
#include "check.hpp"
#include "files_page.hpp"
#include "main_window.hpp"
#include "setup_wizard.hpp"
#include "theme.hpp"

using namespace qrqdelta;

namespace {

QString pictures;  // where to; empty: none

void picture(QWidget& w, const QString& name) {
    QCoreApplication::processEvents();
    if (!pictures.isEmpty()) w.grab().save(QStringLiteral("%1/%2-%3.png").arg(pictures, name, app::language()));
}

void settle() {
    QCoreApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);  // a step that was replaced
}

QString label(QWidget& w, const char* name) {
    auto* l = w.findChild<QLabel*>(QLatin1String(name));
    return l && !l->isHidden() ? l->text() : QString();
}
QPushButton* button(QWidget& w, const QString& name) { return w.findChild<QPushButton*>(name); }
bool shown(QWidget& w, const char* name) {
    auto* b = button(w, QLatin1String(name));
    return b && b->isVisible();
}
void press(QWidget& w, const QString& name) {
    auto* b = button(w, name);
    check::is_true(b && b->isVisible() && b->isEnabled(), "a button to press: " + name.toStdString());
    if (b) b->click();
    settle();
}

// What the other station says: docs/files.md's messages.
QByteArray message(char type, const QByteArray& body = {}) {
    return QByteArray(1, type) + QByteArray(1, char(body.size() >> 8)) + QByteArray(1, char(body.size())) + body;
}
QByteArray u32(quint32 n) {
    QByteArray b;
    for (int s = 24; s >= 0; s -= 8) b.append(char(n >> s));
    return b;
}
const QByteArray MAGIC = "QDF1", WAIT = message(2), ACCEPT = message(3, u32(0)), DONE = message(5);
QByteArray offer(const QByteArray& content, const QByteArray& name, const QByteArray& sender) {
    return message(1, u32(quint32(content.size())) + QCryptographicHash::hash(content, QCryptographicHash::Sha256) + char(name.size()) + name + char(sender.size()) + sender);
}

struct Page {
    QTemporaryDir dir;
    app::Files files{dir.filePath(QStringLiteral("data")), dir.filePath(QStringLiteral("rx"))};
    gui::FilesPage page{files};
    Page() {
        page.resize(980, 660);
        files.set_contact(QStringLiteral("SV1XYZ"), QString::fromUtf8("Νίκος"));
        files.set_contact(QStringLiteral("SV2XYZ"), QString::fromUtf8("Μαρία"));
        files.heard(QStringLiteral("SV1XYZ"));
        files.heard(QStringLiteral("SV9AAA-7"));
        page.show();
        refresh();
    }
    void refresh() {
        QCoreApplication::processEvents();
        page.refresh({});
    }
    void calls_us(const char* call) {
        files.transfer().on_line("CONNECTED " + std::string(call) + " SY1EKQ 2300");
    }
};

void test_transfer(bool greek) {
    check::current_step = greek ? "transfer, Greek" : "transfer, English";
    const auto say = [&](const char* en, const char* el) { return QString::fromUtf8(greek ? el : en); };
    Page p;
    auto& t = p.files.transfer();
    check::equal(label(p.page, "files_title").toStdString(), say("Not ready", "Δεν είναι έτοιμο").toStdString(), "no modem");
    check::is_true(!button(p.page, QStringLiteral("send_file"))->isEnabled(), "nothing to send with");
    check::is_true(button(p.page, QStringLiteral("send_SV1XYZ")) && button(p.page, QStringLiteral("send_SV9AAA-7")), "the contact and the station heard");
    picture(p.page, QStringLiteral("home"));

    const QByteArray content(150000, 'x');
    t.send(QStringLiteral("SY1EKQ"), {}, QStringLiteral("SV1XYZ"), QStringLiteral("antenna.jpg"), content);
    p.refresh();
    check::equal(label(p.page, "transfer_title").toStdString(), say("Calling Νίκος", "Κλήση: Νίκος").toStdString(), "calling");
    t.on_line("CONNECTED SY1EKQ SV1XYZ 2300");
    t.on_data(MAGIC + WAIT);
    p.refresh();
    check::equal(label(p.page, "transfer_title").toStdString(), say("Waiting for Νίκος", "Αναμονή: Νίκος").toStdString(), "their operator is asked");
    t.on_data(ACCEPT);
    // two minutes that end now, as the page's own timer ticks too
    const double start = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count() - 130;
    for (int s = 0; s < 60; ++s) t.tick(start + s, 200 + s * 1500);
    p.refresh();
    auto* bar = p.page.findChild<QProgressBar*>();
    check::is_true(bar->isVisible() && bar->value() > 50 && bar->value() < 70 && label(p.page, "transfer_percent") == QStringLiteral("%1%").arg(bar->value()), "how much is across");
    check::equal(label(p.page, "transfer_title").toStdString(), say("Sending to Νίκος", "Αποστολή προς: Νίκος").toStdString(), "sending");
    check::is_true(label(p.page, "transfer_left").contains(say("minute", "λεπτ")), "how long is left: " + label(p.page, "transfer_left").toStdString());
    check::is_true(shown(p.page, "stop") && !shown(p.page, "done") && !shown(p.page, "again"), "only Stop");
    picture(p.page, QStringLiteral("sending"));
    for (int s = 60; s < 130; ++s) t.tick(start + s, 160000);
    t.on_data(DONE);
    p.refresh();
    check::equal(label(p.page, "transfer_title").toStdString(), say("Νίκος has the file", "Παραδόθηκε: Νίκος").toStdString(), "sent");
    check::is_true(label(p.page, "transfer_mark") == QString(QChar(0x2713)) && shown(p.page, "done") && shown(p.page, "another") && !shown(p.page, "stop"), "ticked");
    picture(p.page, QStringLiteral("sent"));
    t.on_line("DISCONNECTED");
    press(p.page, QStringLiteral("done"));
    p.refresh();
    check::is_true(button(p.page, QStringLiteral("send_file"))->isVisible(), "home again");

    // nobody answers
    t.send(QStringLiteral("SY1EKQ"), {}, QStringLiteral("SV1XYZ"), QStringLiteral("antenna.jpg"), content);
    t.on_line("DISCONNECTED");
    p.refresh();
    check::equal(label(p.page, "transfer_title").toStdString(), say("Νίκος didn't answer", "Δεν απάντησε: Νίκος").toStdString(), "no answer");
    check::is_true(label(p.page, "transfer_mark") == QStringLiteral("!") && shown(p.page, "again") && shown(p.page, "close") && shown(p.page, "test_radio"), "what to do about it");
    picture(p.page, QStringLiteral("failed"));
    press(p.page, QStringLiteral("close"));

    // a contact's file is received without a question
    const QByteArray notes = "the minutes of the meeting";
    p.calls_us("SV2XYZ");
    t.on_data(MAGIC + offer(notes, "Meeting notes.pdf", "Maria"));
    t.on_data(notes.left(9));
    p.refresh();
    check::equal(label(p.page, "transfer_title").toStdString(), say("Μαρία is sending you a file", "Λήψη αρχείου από: Μαρία").toStdString(), "receiving");
    picture(p.page, QStringLiteral("receiving"));
    t.on_data(notes.mid(9));
    p.refresh();
    check::equal(label(p.page, "transfer_title").toStdString(), say("File from Μαρία", "Αρχείο από: Μαρία").toStdString(), "received");
    check::is_true(shown(p.page, "transfer_open") && shown(p.page, "transfer_folder"), "to open");
    picture(p.page, QStringLiteral("received"));
    t.on_line("DISCONNECTED");
    press(p.page, QStringLiteral("done"));

    // a stranger's asks
    p.calls_us("SV3XYZ");
    t.on_data(MAGIC + offer(notes, "<b>run me</b>.exe", ""));
    p.refresh();
    check::is_true(p.page.asking() && shown(p.page, "refuse") && shown(p.page, "receive"), "a stranger's offer asks");
    check::equal(label(p.page, "transfer_title").toStdString(), say("SV3XYZ wants to send you a file", "Θέλει να σας στείλει αρχείο: SV3XYZ").toStdString(), "who");
    picture(p.page, QStringLiteral("asking"));
    press(p.page, QStringLiteral("receive"));
    t.on_data(notes);
    p.refresh();
    check::is_true(!shown(p.page, "transfer_open") && shown(p.page, "transfer_folder"), "a program isn't opened from here: " + label(p.page, "transfer_title").toStdString());
    t.on_line("DISCONNECTED");
    press(p.page, QStringLiteral("done"));
    p.page.show_received();
    picture(p.page, QStringLiteral("inbox"));
    press(p.page, QStringLiteral("received_back"));

    // a photo offers a smaller one
    QImage photo(4000, 3000, QImage::Format_RGB32);
    for (int y = 0; y < photo.height(); ++y)
        for (int x = 0; x < photo.width(); ++x) photo.setPixel(x, y, qRgb((x * y) % 251, (x + 3 * y) % 241, (x ^ y) % 239));
    const QString path = p.dir.filePath(QStringLiteral("mast.png"));
    photo.save(path);
    p.page.offer(path);
    press(p.page, QStringLiteral("to_SV1XYZ"));
    auto* small = p.page.findChild<QRadioButton*>(QStringLiteral("small_photo"));
    check::is_true(small && small->isVisible() && small->isChecked(), "the smaller one is chosen");
    picture(p.page, QStringLiteral("confirm"));
    QFile f(path);
    f.open(QIODevice::ReadOnly);
    const QByteArray full = f.readAll(), less = app::small_photo(QStringLiteral("mast.png"), full);
    check::is_true(!less.isEmpty() && less.size() < full.size() && QImage::fromData(less).width() == app::SMALL_PHOTO_SIDE, "smaller, and a picture");
    check::is_true(app::small_photo(QStringLiteral("mast.pdf"), full).isEmpty() && app::small_photo(QStringLiteral("x.jpg"), QByteArray(400000, 'j')).isEmpty(), "only of a photo");
    press(p.page, QStringLiteral("confirm_cancel"));
}

int free_ports() {
    for (;;) {
        QTcpServer a, b, c;
        if (!a.listen(QHostAddress::LocalHost) || a.serverPort() > 65000) continue;
        if (b.listen(QHostAddress::LocalHost, a.serverPort() + 1) && c.listen(QHostAddress::LocalHost, a.serverPort() + 2)) return a.serverPort();
    }
}

// The first start, on pipe audio: each question's answer is in the settings after it.
void test_wizard(const QTemporaryDir& dir) {
    check::current_step = "wizard";
    app::set_language(QStringLiteral("en"));
    const std::string in = dir.filePath(QStringLiteral("in.f32")).toStdString();
    QFile(QString::fromStdString(in)).open(QIODevice::WriteOnly);
    app::Args a;
    a.audio_io = "pipe:" + in + "," + dir.filePath(QStringLiteral("out.f32")).toStdString();
    a.rig = false;
    a.command_port = free_ports();
    a.kiss_port = a.command_port + 2;
    QSettings store(dir.filePath(QStringLiteral("first.ini")), QSettings::IniFormat);
    store.setValue(QLatin1String(app::RECEIVED_DIR_KEY), dir.filePath(QStringLiteral("rx")));
    check::is_true(app::first_start(a, store) == (config::PROFILE == "fm"), "no callsign: a first start");
    if constexpr (config::PROFILE != "fm") return;
    auto w = std::make_unique<gui::MainWindow>(a, store);
    std::optional<gui::SetupWizard::Step> again;
    w->reopen = [&](std::optional<gui::SetupWizard::Step> s) { again = s; };
    w->start_setup();
    w->show();
    check::is_true(!shown(*w, "page_modem") && !shown(*w, "menu"), "nothing else to press");
    picture(*w, QStringLiteral("wizard-1"));
    w->findChild<QRadioButton*>(QStringLiteral("language_el"))->click();
    settle();
    check::equal(label(*w, "setup_title").toStdString(), std::string("Επιλέξτε γλώσσα"), "in the language picked");
    press(*w, QStringLiteral("setup_next"));
    check::is_true(again == gui::SetupWizard::CALL && store.value(QStringLiteral("language")).toString() == QStringLiteral("el"), "the window is made again in it");
    w.reset();  // its ports
    w = std::make_unique<gui::MainWindow>(a, store);
    w->start_setup(*again);
    w->show();
    picture(*w, QStringLiteral("wizard-2"));
    press(*w, QStringLiteral("setup_next"));
    check::is_true(!label(*w, "setup_error").isEmpty(), "a callsign is needed");
    w->findChild<QLineEdit*>(QStringLiteral("setup_call"))->setFocus();
    auto* call = w->findChild<QLineEdit*>(QStringLiteral("setup_call"));
    call->setText(QStringLiteral("sy1ekq"));
    Q_EMIT call->textEdited(call->text());
    press(*w, QStringLiteral("setup_next"));
    check::equal(store.value(QStringLiteral("mycall")).toString().toStdString(), std::string("SY1EKQ"), "the callsign, in capitals");
    auto* setup = w->findChild<gui::SetupWizard*>();
    setup->find_cable = [] { return std::optional(app::Cable{"Digirig", "rts", "COM5", false, "Microphone (USB PnP Sound Device)", "Speakers (USB PnP Sound Device)"}); };
    press(*w, QStringLiteral("cable_look"));
    check::is_true(label(*w, "cable_text").contains(QStringLiteral("Digirig")), "the cable");
    picture(*w, QStringLiteral("wizard-3"));
    w->findChild<QRadioButton*>(QStringLiteral("radio_mobile"))->click();
    check::is_true(w->findChild<QRadioButton*>(QStringLiteral("socket_flat"))->isVisible(), "a base radio: which socket");
    w->findChild<QRadioButton*>(QStringLiteral("radio_d578uv"))->click();
    press(*w, QStringLiteral("setup_next"));
    check::is_true(store.value(QStringLiteral("ptt_method")).toString() == QStringLiteral("rts") && store.value(QStringLiteral("ptt_device")).toString() == QStringLiteral("COM5") &&
                       store.value(QStringLiteral("rig_model")).toInt() == 0 && store.value(QStringLiteral("ptt_on_delay_ms")).toInt() == 300 && store.value(QStringLiteral("tx_path")).toString() == QStringLiteral("mic"),
                   "the radio's settings");
    check::equal(setup->step() == gui::SetupWizard::TEST, true, "the test");
    QCoreApplication::processEvents(QEventLoop::AllEvents, 300);
    picture(*w, QStringLiteral("wizard-4"));
    press(*w, QStringLiteral("test_again"));
    check::is_true(!label(*w, "test_light_note").isEmpty() && !shown(*w, "light_yes"), "no such port here: said, and nothing asked");
    check::is_true(!app::first_start(w->station().args(), store), "not a first start any more");
    press(*w, QStringLiteral("setup_next"));
    check::is_true(!w->findChild<gui::SetupWizard*>() && w->files_page()->isVisible() && shown(*w, "menu"), "the Files page");
    check::is_true(!shown(*w, "page_modem"), "on its own");
    picture(*w, QStringLiteral("window"));
    w->findChild<QAction*>(QStringLiteral("menu_modem"))->trigger();
    check::is_true(shown(*w, "page_modem") && shown(*w, "page_files") && w->findChild<QLabel*>(QStringLiteral("link_state"))->isVisible(), "the modem's pages, from the menu");
    picture(*w, QStringLiteral("window-modem"));
    press(*w, QStringLiteral("page_files"));
    check::is_true(w->files_page()->isVisible() && !shown(*w, "page_modem"), "and back");
}

}  // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_FORCE_STDERR_LOGGING", "1");
    check::report_crashes_instead_of_prompting();
    check::Watchdog dog(100, "files_page");
    QApplication app(argc, argv);
    if (argc > 1) pictures = QString::fromLocal8Bit(argv[1]);
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/qrq-delta-hf-256.png")));
    gui::theme::apply(app);
    QTemporaryDir dir;
    for (const bool greek : {false, true}) {
        gui::theme::choose(greek ? gui::theme::Appearance::DARK : gui::theme::Appearance::LIGHT);
        app::set_language(greek ? QStringLiteral("el") : QStringLiteral("en"));
        test_transfer(greek);
    }
    test_wizard(dir);
    return check::report("files_page");
}
