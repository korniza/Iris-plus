// The Android app's screens (Main.qml with all it has), offscreen on a
// desktop: the setup wizard, the Files screen through every step of a
// transfer, and Back, in English and in Greek. The modem and the phone are
// fakes (fakes/, test_phone.hpp); the files are app::Files, the other station
// the bytes it would send (docs/files.md).
//   test_phone DIR    saves a picture of each, for the docs and for a look

#include <QCryptographicHash>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QKeyEvent>
#include <QPainter>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QUrl>

#include <chrono>
#include <memory>
#include <optional>
#include <string>

#include "app/language.hpp"
#include "app/radio_setup.hpp"
#include "app/settings.hpp"
#include "check.hpp"
#include "phone_screens.hpp"
#include "test_phone.hpp"

using namespace qrqdelta;

namespace {

QString pictures;
QQuickWindow* window = nullptr;
QStringList warnings;

void settle(int ms = 30) {
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
    do QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    while (std::chrono::steady_clock::now() < until);
}
void picture(const QString& name) {
    settle(300);  // Material's animations
    if (!pictures.isEmpty()) window->grabWindow().save(QStringLiteral("%1/phone-%2-%3.png").arg(pictures, name, app::language()));
}
QQuickItem* find(QQuickItem* in, const QString& name) {  // the one that shows, if there are several
    for (QQuickItem* c : in->childItems()) {
        if (c->objectName() == name && c->isVisible()) return c;
        if (auto* f = find(c, name)) return f;
    }
    return nullptr;
}
QQuickItem* item(const char* name) { return find(window->contentItem()->parentItem() ? window->contentItem()->parentItem() : window->contentItem(), QLatin1String(name)); }
bool shown(const char* name) { return item(name) != nullptr; }
QString text(const char* name, const char* property = "text") {
    auto* i = item(name);
    return i ? i->property(property).toString() : QString();
}
std::string title() { return text("heading").toStdString(); }
void press(const char* name) {
    auto* i = item(name);
    check::is_true(i && i->isEnabled(), std::string("a button to press: ") + name);
    if (!i) return;
    i->forceActiveFocus(Qt::TabFocusReason);  // from the keyboard, wherever the page is scrolled to
    for (const auto what : {QEvent::KeyPress, QEvent::KeyRelease}) {
        QKeyEvent e(what, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "));
        QCoreApplication::sendEvent(window, &e);
    }
    settle();
}
void type(const char* name, const QString& words) {
    auto* i = item(name);
    check::is_true(i, std::string("a field: ") + name);
    if (i) i->setProperty("text", words);
}
bool back() {  // Android's: false when the app was sent to the background or left
    TestHost::it().backgrounded = false;
    window->close();
    settle();
    const bool stayed = window->isVisible() && !TestHost::it().backgrounded;
    window->show();
    return stayed;
}

QByteArray message(char type, const QByteArray& body = {}) { return QByteArray(1, type) + QByteArray(1, char(body.size() >> 8)) + QByteArray(1, char(body.size())) + body; }
QByteArray u32(quint32 n) {
    QByteArray b;
    for (int s = 24; s >= 0; s -= 8) b.append(char(n >> s));
    return b;
}
const QByteArray MAGIC = "QDF1", ACCEPT = message(3, u32(0)), DONE = message(5);
QByteArray offer(const QByteArray& content, const QByteArray& name) {
    return message(1, u32(quint32(content.size())) + QCryptographicHash::hash(content, QCryptographicHash::Sha256) + char(name.size()) + name + char(0));
}

int free_ports() {
    for (;;) {
        QTcpServer a, b, c;
        if (!a.listen(QHostAddress::LocalHost) || a.serverPort() > 65000) continue;
        if (b.listen(QHostAddress::LocalHost, a.serverPort() + 1) && c.listen(QHostAddress::LocalHost, a.serverPort() + 2)) return a.serverPort();
    }
}

// The phone: settings in QSettings, a station on pipe audio, files in `dir`.
struct FakePhone {
    QTemporaryDir dir;
    std::unique_ptr<app::Files> files;
    std::unique_ptr<app::Station> station;
    app::Args base;
    std::optional<app::Cable> cable;
    QString opened, shared, photo;

    FakePhone() {
        const std::string in = dir.filePath(QStringLiteral("in.f32")).toStdString();
        QFile(QString::fromStdString(in)).open(QIODevice::WriteOnly);
        base.audio_io = "pipe:" + in + "," + dir.filePath(QStringLiteral("out.f32")).toStdString();
        base.rig = base.realtime = false;
        base.command_port = free_ports();
        base.kiss_port = base.command_port + 2;
        make_files();
        auto& p = androidapp::phone();
        p.files = [this] { return files.get(); };
        p.set_files = [this](bool on) {
            if (on) make_files();
            else files.reset();
        };
        p.station = [this] { return station.get(); };
        p.stopped_why = [] { return QString(); };
        p.load_args = [this] {
            QSettings s;
            app::Args a = app::load_settings(s, base);
            a.audio_io = base.audio_io, a.command_port = base.command_port, a.kiss_port = base.kiss_port;
            return a;
        };
        p.save_args = [this](const app::Args& a) {
            QSettings s;
            app::save_settings(s, a);
            if (station) start();
        };
        p.find_cable = [this] { return cable; };
        p.hand_over = [this](const QString& path, bool open) {
            (open ? opened : shared) = path;
            return true;
        };
        p.take_photo = [this] { return photo; };
        TestHost::it().on_start = [this] { start(); };
    }
    ~FakePhone() {
        if (files) files->detach();
    }
    void make_files() { files = std::make_unique<app::Files>(dir.filePath(QStringLiteral("data")), dir.filePath(QStringLiteral("rx"))); }
    void start() {
        if (files) files->detach();
        station.reset();
        station = std::make_unique<app::Station>(androidapp::phone().load_args());
        if (files) files->attach(*station);
        station->start();
        TestHost::it().running = true;
    }
    void unplug() {
        if (files) files->detach();
        station.reset();
    }
    void stop() {
        if (files) files->detach();
        station.reset();
        TestHost::it().running = false;
        Q_EMIT TestHost::it().changed();
    }
};

void test_wizard(FakePhone& p) {
    check::current_step = "wizard";
    check::equal(title(), std::string("Choose your language"), "a first start begins with the language, in English");
    picture(QStringLiteral("wizard-1"));
    press("language_el");
    check::equal(title(), std::string("Επιλέξτε γλώσσα"), "in the language picked, at once");
    check::equal(text("next_1").toStdString(), std::string("Επόμενο"), "its button too");
    press("next_1");
    press("next_2");
    check::is_true(!text("setup_error").isEmpty(), "a callsign is needed");
    type("setup_call", QStringLiteral("sy1ekq"));
    type("setup_name", QString::fromUtf8("Ζαχαρίας"));
    picture(QStringLiteral("wizard-2"));
    press("next_2");
    check::equal(QSettings().value(QStringLiteral("mycall")).toString().toStdString(), std::string("SY1EKQ"), "the callsign, in capitals");
    check::is_true(shown("radio_d878uv") && !shown("socket_flat"), "the radios");
    press("radio_mobile");
    check::is_true(shown("socket_flat"), "a base radio: which socket");
    press("socket_flat");
    p.cable = app::Cable{"Digirig", "rts", "usb:10c4:ea60", false, {}, {}};
    TestHost::it().cable = true;
    Q_EMIT TestHost::it().changed();
    picture(QStringLiteral("wizard-3"));
    check::is_true(back() && shown("setup_call"), "Back goes a step back");
    press("next_2");
    press("radio_d578uv");
    press("next_3");
    QSettings s;
    check::is_true(s.value(QStringLiteral("ptt_method")).toString() == QLatin1String("rts") && s.value(QStringLiteral("tx_path")).toString() == QLatin1String("mic") &&
                       s.value(QStringLiteral("ptt_on_delay_ms")).toInt() == 300,
                   "the radio's settings");
    check::is_true(TestHost::it().asked && TestHost::it().starts > 0 && p.station, "Android's permission asked for, and the modem started");
    settle(400);
    picture(QStringLiteral("wizard-4"));
    press("test_again");
    settle(300);
    check::is_true(!shown("light_yes") && shown("test_again"), "no such port here: nothing asked");
    press("finish");
    check::is_true(shown("home") && !app::first_start(androidapp::phone().load_args(), s), "then the files");
}

void test_files(FakePhone& p, bool greek) {
    check::current_step = greek ? "files, Greek" : "files, English";
    const auto say = [&](const char* en, const char* el) { return std::string(greek ? el : en); };
    auto& t = p.files->transfer();
    check::equal(title(), say("Ready", "Έτοιμο"), "ready");
    check::is_true(shown("send_file") && item("send_file")->isEnabled() && !shown("start_modem"), "to send");
    picture(QStringLiteral("home"));

    // a contact, changed and back
    press("station_SV1XYZ");
    check::equal(title(), std::string("Νίκος, SV1XYZ"), "the contact");
    picture(QStringLiteral("station"));
    press("station_edit");
    type("contact_name", QStringLiteral("Nick"));
    picture(QStringLiteral("contact"));
    press("contact_save");
    check::is_true(text("station_SV1XYZ").startsWith(QLatin1String("Nick")), "renamed");
    p.files->set_contact(QStringLiteral("SV1XYZ"), QString::fromUtf8("Νίκος"));
    press("add_contact");
    type("contact_call", QStringLiteral("hello"));
    press("contact_save");
    check::is_true(text("contact_error").contains(QLatin1String("HELLO")), "not a callsign");
    check::is_true(back() && shown("home"), "Back to the home");

    // a photo taken, and who it is for
    QImage big(3000, 2000, QImage::Format_RGB32);
    for (int y = 0; y < big.height(); ++y)
        for (int x = 0; x < big.width(); ++x) big.setPixel(x, y, qRgb((x * 7 + y) % 256, (x ^ y) % 256, (y * 5) % 256));
    p.photo = p.dir.filePath(QStringLiteral("photo.jpg"));
    big.save(p.photo, "JPG", 90);
    press("take_photo");
    Q_EMIT qGuiApp->applicationStateChanged(Qt::ApplicationActive);
    settle();
    check::equal(title(), say("Who is it for?", "Για ποιον είναι;"), "who");
    check::is_true(shown("to_SV1XYZ") && !QFile::exists(p.photo), "the stations; the photo isn't left behind");
    picture(QStringLiteral("who"));
    type("who_call", QStringLiteral("nobody"));
    press("who_next");
    check::is_true(text("who_error").contains(QLatin1String("NOBODY")), "not a callsign");
    press("to_SV1XYZ");
    check::is_true(shown("small_photo") && item("small_photo")->property("checked").toBool() && item("confirm_send")->isEnabled(), "a smaller one is offered first");
    picture(QStringLiteral("confirm"));
    check::is_true(back() && shown("home"), "Back: nothing is sent");

    // sent: from here the other station is ours to play, and the modem is not to hear of it
    p.unplug();
    const QByteArray content(150000, 'x');
    t.send(QStringLiteral("SY1EKQ"), {}, QStringLiteral("SV1XYZ"), QStringLiteral("antenna.jpg"), content);
    settle();
    check::equal(title(), say("Calling Νίκος", "Κλήση: Νίκος"), "calling");
    t.on_line("CONNECTED SY1EKQ SV1XYZ 2300");
    t.on_data(MAGIC + ACCEPT);
    const double start = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count() - 130;
    for (int s = 0; s < 60; ++s) t.tick(start + s, 200 + s * 1500);
    settle();
    check::equal(title(), say("Sending to Νίκος", "Αποστολή προς: Νίκος"), "sending");
    check::is_true(text("percent").endsWith(QLatin1Char('%')) && !text("left").isEmpty() && shown("stop") && !shown("done"), "how far it is");
    picture(QStringLiteral("sending"));
    check::is_true(!back(), "Back leaves it to go on");
    for (int s = 60; s < 130; ++s) t.tick(start + s, 160000);
    t.on_data(DONE);
    settle();
    check::equal(title(), say("Νίκος has the file", "Παραδόθηκε: Νίκος"), "sent");
    picture(QStringLiteral("sent"));
    t.on_line("DISCONNECTED");
    press("done");

    // nobody there
    t.send(QStringLiteral("SY1EKQ"), {}, QStringLiteral("SV1XYZ"), QStringLiteral("antenna.jpg"), content);
    t.on_line("DISCONNECTED");
    settle();
    check::is_true(shown("again") && shown("test_radio") && shown("close"), "what to do about it");
    picture(QStringLiteral("failed"));
    press("test_radio");
    check::is_true(shown("test_again") && !shown("next_3"), "the radio's test");
    check::is_true(back() && shown("home"), "and back");

    // a stranger's file, asked about; a contact's would not be
    const QByteArray notes = "the minutes of the meeting";
    t.on_line("CONNECTED SV3XYZ SY1EKQ 2300");
    t.on_data(MAGIC + offer(notes, "Notes.pdf"));
    settle();
    check::is_true(shown("refuse") && shown("receive") && shown("transfer_add"), "asked");
    picture(QStringLiteral("asking"));
    press("receive");
    t.on_data(notes);
    settle();
    check::is_true(shown("transfer_open") && shown("transfer_share"), "received");
    picture(QStringLiteral("received"));
    press("transfer_open");
    check::is_true(p.opened.endsWith(QLatin1String(".pdf")) && QFile::exists(p.opened), "opened by another app");
    t.on_line("DISCONNECTED");
    press("done");
    press("received_files");
    check::is_true(shown("open_0"), "in the list");
    picture(QStringLiteral("list"));
    check::is_true(back() && shown("home"), "Back to the home");

    p.start();

    // the settings, and the modem's own screen from there
    window->setProperty("page", QStringLiteral("settings"));
    picture(QStringLiteral("settings"));
    press("modem_screen");
    picture(QStringLiteral("modem"));
    check::is_true(back() && shown("modem_screen"), "Back to the settings");
    window->setProperty("page", QStringLiteral("files"));
    settle();
}

// Everything still there, and no wider than the phone, at Android's largest text.
void test_large_text() {
    check::current_step = "large text";
    window->setProperty("fontScale", 2.0);
    settle(200);
    for (const char* name : {"send_file", "take_photo", "station_SV1XYZ", "received_files"}) {
        auto* i = item(name);
        check::is_true(i && i->mapToScene(QPointF(0, 0)).x() >= 0 && i->mapToScene(QPointF(i->width(), 0)).x() <= window->width(), std::string("fits: ") + name);
    }
    picture(QStringLiteral("large"));
    window->setProperty("fontScale", 1.0);
}

void test_off(FakePhone& p) {
    check::current_step = "turned off";
    window->setProperty("page", QStringLiteral("settings"));
    settle();
    auto* on = item("files_on");
    check::is_true(on, "its switch");
    if (!on) return;
    on->setProperty("checked", false);
    QMetaObject::invokeMethod(on, "toggled");
    settle();
    check::is_true(!p.files && !shown("modem_screen") && window->property("tabPages").toStringList().first() == QLatin1String("modem"), "the modem's tab instead");
    on->setProperty("checked", true);
    QMetaObject::invokeMethod(on, "toggled");
    settle();
    check::is_true(p.files && shown("modem_screen"), "and on again");
}

}  // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_QUICK_BACKEND", "software");
    qputenv("QT_FORCE_STDERR_LOGGING", "1");
    check::report_crashes_instead_of_prompting();
    check::Watchdog dog(100, "phone");
    QGuiApplication app(argc, argv);
    if (argc > 1) pictures = QString::fromLocal8Bit(argv[1]);
    QTemporaryDir conf;
    QCoreApplication::setOrganizationName(QStringLiteral("test"));
    QCoreApplication::setApplicationName(QStringLiteral("QRQ-Delta"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, conf.path());
    FakePhone phone;
    app::set_language(QStringLiteral("en"));
    {
        QQmlApplicationEngine engine;
        QObject::connect(&engine, &QQmlApplicationEngine::warnings, [](const QList<QQmlError>& all) {
            for (const auto& w : all) warnings << w.toString();
        });
        engine.load(QUrl(QStringLiteral("qrc:/qt/qml/QRQ-Delta HF/Main.qml")));
        check::is_true(!engine.rootObjects().isEmpty(), "Main.qml loads");
        if (engine.rootObjects().isEmpty()) return check::report("phone");
        window = qobject_cast<QQuickWindow*>(engine.rootObjects().front());
        window->resize(412, 860);
        settle(200);
        test_wizard(phone);
        phone.files->set_contact(QStringLiteral("SV1XYZ"), QString::fromUtf8("Νίκος"));
        phone.files->set_contact(QStringLiteral("SV2XYZ"), QString::fromUtf8("Μαρία"));
        phone.files->heard(QStringLiteral("SV1XYZ"));
        settle();
        auto* setup = window->findChild<PhoneSetup*>();
        for (const bool greek : {false, true}) {
            setup->setLanguage(greek ? QStringLiteral("el") : QStringLiteral("en"));
            window->setProperty("page", QStringLiteral("settings"));
            settle();
            if (auto* choice = item("appearance")) {
                choice->setProperty("currentIndex", greek ? 2 : 1);
                QMetaObject::invokeMethod(choice, "activated", Q_ARG(int, greek ? 2 : 1));
            }
            window->setProperty("page", QStringLiteral("files"));
            settle();
            test_files(phone, greek);
        }
        test_large_text();
        test_off(phone);
        phone.stop();
    }
    for (const QString& w : warnings)
        // on an older desktop's Qt: the colour scheme is 6.5's, Accessible.announce 6.8's
        if (!(w.contains(QLatin1String("Colors.qml")) || w.contains(QLatin1String("announce")) || w.endsWith(QLatin1String("TypeError: Type error"))) || QT_VERSION >= QT_VERSION_CHECK(6, 8, 0))
            check::is_true(false, "a QML warning: " + w.toStdString());
    return check::report("phone");
}
