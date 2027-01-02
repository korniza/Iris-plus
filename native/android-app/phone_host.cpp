#include "phone_host.hpp"

#include <QDir>
#include <QFile>
#include <QJniEnvironment>
#include <QJniObject>
#include <QSettings>
#include <QStandardPaths>
#include <QString>
#include <QtCore/qcoreapplication_platform.h>

#include <cstdio>
#include <exception>
#include <string>
#include <utility>
#include <vector>

#include "app/log.hpp"
#include "app/radio_setup.hpp"
#include "app/settings.hpp"
#include "audio/card.hpp"
#include "modem.hpp"
#include "phone_screens.hpp"
#include "rig/android/androidrig.hpp"

namespace qrqdelta::androidapp {

namespace {

std::optional<app::Cable> find_cable() {
    std::vector<rig::SerialPort> ports;
    std::vector<std::string> inputs, outputs;
    try {
        for (const auto& d : rig::android::usb_devices()) {
            rig::SerialPort p{d.id, d.label, 0, 0};
            if (std::sscanf(d.id.c_str(), "usb:%4x:%4x", &p.vendor, &p.product) == 2) ports.push_back(std::move(p));
        }
        for (const auto& d : audio::card::input_devices()) inputs.push_back(d.name);
        for (const auto& d : audio::card::output_devices()) outputs.push_back(d.name);
    } catch (const std::exception& e) {
        app::log_line(app::ERROR, std::string("looking for the radio's interface: ") + e.what());
    }
    // no CM108 keying: Android gives an app no HID device of a sound card it uses itself
    return app::find_cable(ports, {}, inputs, outputs);
}

void save_args(app::Args a) {
    if (a.rig && (a.ptt_method == "dtr" || a.ptt_method == "rts") && a.ptt_device.rfind("usb:", 0) == 0) {
        a.rig_device = a.ptt_device;  // load_args() has them the same one
        QSettings().setValue(QLatin1String(RIG_CONNECTION_KEY), QStringLiteral("usb"));
    }
    QSettings s;
    app::save_settings(s, a);
    Modem::instance().restart();
}

// A static method of ours that takes a Context and a path, and says if it worked.
template <typename... More>
bool call_java(const char* cls, const char* method, const char* signature, const QString& path, More... more) {
    const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    const bool ok = QJniObject::callStaticMethod<jboolean>(cls, method, signature, ctx.object(), QJniObject::fromString(path).object<jstring>(), more...);
    return !QJniEnvironment().checkAndClearExceptions() && ok;
}

QString take_photo() {
    // in the directory res/xml/shared_paths.xml lends out, as the log's copy
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/shared");
    const QString path = dir + QStringLiteral("/photo.jpg");
    QDir().mkpath(dir);
    QFile::remove(path);
    return call_java("io/github/korniza/qrqdelta/Share", "takePhoto", "(Landroid/content/Context;Ljava/lang/String;)Z", path) ? path : QString();
}

}  // namespace

void fill_in_phone() {
    Phone& p = phone();
    p.files = [] { return Modem::instance().files(); };
    p.set_files = [](bool on) {
        QSettings().setValue(QLatin1String(app::FILES_KEY), on);
        Modem::instance().set_files(on);
    };
    p.station = [] { return Modem::instance().station(); };
    p.stopped_why = [] { return QString::fromStdString(Modem::instance().error()); };
    p.load_args = load_args;
    p.save_args = save_args;
    p.find_cable = find_cable;
    p.hand_over = [](const QString& path, bool open) {
        return call_java("io/github/korniza/qrqdelta/Share", "file", "(Landroid/content/Context;Ljava/lang/String;Z)Z", path, static_cast<jboolean>(open));
    };
    p.take_photo = take_photo;
}

}  // namespace qrqdelta::androidapp
