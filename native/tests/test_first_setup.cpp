// What the simple screens are made of, without one: the languages and their
// files, the cable found from what is plugged in, the settings a radio's
// choice gives, and the words of sizes and times.

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonObject>
#include <QTemporaryDir>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <optional>
#include <string>
#include <vector>

#include "app/files_view.hpp"
#include "app/language.hpp"
#include "app/radio_setup.hpp"
#include "check.hpp"
#include "rig/serial_ports.hpp"

using namespace qrqdelta;

namespace {

void test_languages() {
    check::current_step = "languages";
    const auto& all = app::languages();
    check::equal(all.front().code.toStdString(), std::string("en"), "English first");
    const auto greek = std::find_if(all.begin(), all.end(), [](const app::Language& l) { return l.code == QLatin1String("el"); });
    check::is_true(greek != all.end() && greek->english == QStringLiteral("Greek"), "Greek is there");
    const auto say = [](const char* code, const char* english, int n = -1) {
        app::set_language(QLatin1String(code));
        return app::text(english, n).toStdString();
    };
    check::equal(say("en", "Heard %n minutes ago", 1), std::string("Heard 1 minute ago"), "English, one");
    check::equal(say("en", "Heard %n minutes ago", 4), std::string("Heard 4 minutes ago"), "English, many");
    check::equal(say("el", "Heard %n minutes ago", 1), std::string("Ακούστηκε πριν 1 λεπτό"), "Greek, one");
    check::equal(say("el", "Heard %n minutes ago", 4), std::string("Ακούστηκε πριν 4 λεπτά"), "Greek, many");
    check::equal(say("el", "&Cancel"), std::string("Άκυρο"), "a menu's underlined letter isn't part of the text");
    check::equal(say("el", "no such text"), std::string("no such text"), "what has no translation stays English");
    check::equal(say("tlh", "Cancel"), std::string("Cancel"), "a language nobody wrote is English");
    check::equal(app::language().toStdString(), std::string("en"), "and says so");
    app::set_language(QStringLiteral("el"));
    check::is_true(app::texts().value(QStringLiteral("Cancel")) == QString::fromUtf8("Άκυρο") && app::texts().value(QStringLiteral("Heard %n minutes ago")).isUndefined(), "the web page's");

    const auto plural = [](const char* l, std::initializer_list<int> ns) {
        std::string s;
        for (const int n : ns) s += std::string(app::plural(QLatin1String(l), n)) + " ";
        return s;
    };
    check::equal(plural("el", {0, 1, 2, 21}), std::string("other one other other "), "Greek plurals");
    check::equal(plural("pl", {1, 2, 5, 12, 22}), std::string("one few many many few "), "Polish");
    check::equal(plural("ru", {1, 11, 21, 23, 25}), std::string("one many one few many "), "Russian");
    check::equal(plural("fr", {0, 1, 2}), std::string("one one other "), "French");
    check::equal(plural("ja", {1, 2}), std::string("other other "), "Japanese");
    check::equal(plural("ar", {0, 1, 2, 3, 11, 100}), std::string("zero one two few many other "), "Arabic");
    app::set_language(QStringLiteral("en"));
}

void test_cable() {
    check::current_step = "cable";
    const rig::SerialPort digirig{"/dev/serial/by-id/digirig", "CP2102N USB to UART Bridge Controller", 0x10C4, 0xEA60};
    const rig::SerialPort aioc{"COM7", "All-In-One-Cable", 0x1209, 0x7388};
    const std::vector<std::string> sound{"Built-in Audio", "USB PnP Sound Device"};
    auto c = app::find_cable({digirig}, {}, sound, sound);
    check::is_true(c && c->name == "Digirig" && c->ptt_method == "rts" && c->port == digirig.device && c->input == sound[1] && c->output == sound[1], "a Digirig");
    check::is_true(!app::find_cable({digirig}, {}, {"Built-in Audio"}, {"Built-in Audio"}), "a serial adapter with no sound card is anything");
    c = app::find_cable({aioc, digirig}, {}, {"Built-in Audio", "AIOC Audio"}, {"Built-in Audio", "AIOC Audio"});
    check::is_true(c && c->name == "AIOC" && c->ptt_method == "dtr" && c->rts_low && c->input == "AIOC Audio", "an AIOC");
    check::is_true(!app::find_cable({}, {}, sound, sound), "a USB headset isn't a radio's cable");

    app::Args a;
    a.mycall = "N0SET";
    for (const auto& k : app::radio_kinds())
        for (const bool flat : {false, true}) {
            const app::Args b = app::set_radio(a, k.id, flat, app::find_cable({digirig}, {}, sound, sound));
            const auto wrong = app::check(b);
            check::is_true(!wrong, std::string("the settings of ") + k.id + " are valid: " + wrong.value_or(""));
            check::equal(b.tx_path, std::string(flat && k.flat ? "flat" : "mic"), std::string("its socket: ") + k.id);
            check::is_true(b.rig && b.ptt_method == "rts" && b.ptt_device == digirig.device && b.input_device == sound[1], "its cable");
        }
    check::is_true(!app::set_radio(a, "d878uv", false, std::nullopt).rig, "no cable: no rigctld to wait for");
    const auto loud = [](double db) { return app::sound_view(std::pow(10.0, db / 20))[QStringLiteral("text")].toString().toStdString(); };
    check::equal(loud(-1) + ", " + loud(-12) + ", " + loud(-50) + ", " + loud(-90), std::string("Too loud, Level good, Quiet, No sound"), "the level, in words");
}

void test_ports() {
#if defined(Q_OS_LINUX)
    check::current_step = "serial ports";
    QTemporaryDir dir;
    QDir d(dir.path());
    const auto put = [&](const QString& path, const QByteArray& text) {
        QFile f(d.filePath(path));
        check::is_true(f.open(QIODevice::WriteOnly) && f.write(text) == text.size(), "write " + path.toStdString());
    };
    const QString usb = QStringLiteral("sys/devices/usb1/1-2");
    for (const QString& p : {usb + QStringLiteral("/1-2:1.0/ttyUSB3"), QStringLiteral("sys/class/tty/ttyUSB3"), QStringLiteral("sys/class/tty/tty0"), QStringLiteral("dev/serial/by-id")}) d.mkpath(p);
    put(usb + QStringLiteral("/idVendor"), "10c4\n");
    put(usb + QStringLiteral("/idProduct"), "ea60\n");
    put(usb + QStringLiteral("/product"), "CP2102N\n");
    QFile::link(d.filePath(usb + QStringLiteral("/1-2:1.0/ttyUSB3")), d.filePath(QStringLiteral("sys/class/tty/ttyUSB3/device")));
    QFile::link(QStringLiteral("../../ttyUSB3"), d.filePath(QStringLiteral("dev/serial/by-id/usb-Silicon_Labs-if00")));
    const auto found = rig::find_serial_ports(d.filePath(QStringLiteral("sys")).toStdString(), d.filePath(QStringLiteral("dev")).toStdString());
    check::equal(found.size(), std::size_t{1}, "the USB one, and not the console");
    if (found.size() == 1) {
        check::equal(found[0].device, d.filePath(QStringLiteral("dev/serial/by-id/usb-Silicon_Labs-if00")).toStdString(), "by the name that stays");
        check::is_true(found[0].name == "CP2102N" && found[0].vendor == 0x10C4 && found[0].product == 0xEA60, "what it is");
    }
    check::is_true(rig::find_serial_ports("/nowhere", "/nowhere").empty(), "no sysfs, no ports");
#endif
}

void test_words() {
    check::current_step = "words";
    const auto both = [](const char* l, auto&& f) {
        app::set_language(QLatin1String(l));
        return f().toStdString();
    };
    check::equal(both("en", [] { return app::size_text(4'200'000) + QStringLiteral(", ") + app::size_text(150'000) + QStringLiteral(", ") + app::size_text(26); }), std::string("4.2 MB, 150 kB, 26 B"), "sizes");
    check::equal(both("el", [] { return app::size_text(4'200'000); }), std::string("4,2 MB"), "a Greek decimal comma");
    check::equal(both("en", [] { return app::duration_text(170) + QStringLiteral(", ") + app::duration_text(20) + QStringLiteral(", ") + app::duration_text(3600 + 20 * 60); }),
                 std::string("about 3 minutes, less than 1 minute, about 1 hour and 20 minutes"), "how long");
    check::equal(both("el", [] { return app::duration_text(3600 + 20 * 60); }), std::string("περίπου 1 ώρα και 20 λεπτά"), "in Greek");
    const QDateTime noon(QDate(2027, 1, 2), QTime(12, 52));
    const auto when = [&](const QDateTime& t) { return app::when_text(t.toMSecsSinceEpoch(), noon.addSecs(3600).toMSecsSinceEpoch()); };
    check::equal(both("en", [&] { return when(noon) + QStringLiteral(", ") + when(noon.addDays(-1)) + QStringLiteral(", ") + when(noon.addDays(-3)); }), std::string("12:52, yesterday, 30 December 2026"), "when");
    check::equal(both("el", [&] { return when(noon.addDays(-3)); }), std::string("30 Δεκεμβρίου 2026"), "a Greek date");
}

}  // namespace

int main(int argc, char** argv) {
    check::report_crashes_instead_of_prompting();
    QCoreApplication app(argc, argv);
    test_languages();
    test_cable();
    test_ports();
    test_words();
    return check::report("first_setup");
}
