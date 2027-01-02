// qrq-delta-hf-gui: the station of qrq-delta-hf-host with a status window and a
// settings dialog. Settings come from the config file (app::open_config),
// then qrq-delta-hf-host's flags on the command line override them for this run.

#include <QApplication>
#include <QIcon>
#include <QSettings>
#include <QTimer>

#include <clocale>
#include <cstdio>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

#include "app/language.hpp"
#include "app/log_dir.hpp"
#include "app/radio_setup.hpp"
#include "config/brand.hpp"
#include "app/station.hpp"
#include "main_window.hpp"
#include "settings_dialog.hpp"
#include "theme.hpp"

using namespace qrqdelta;

int main(int argc, char** argv) {
    QApplication qapp(argc, argv);  // takes Qt's own flags out of argv first
    std::setlocale(LC_NUMERIC, "C");  // Qt set it from the environment; the protocol's numbers use "." (#164)
    QCoreApplication::setOrganizationName(QString::fromStdString(config::brand("QRQ-Delta HF")));
    QCoreApplication::setApplicationName(QString::fromStdString(config::brand("qrq-delta-hf-gui")));
    QCoreApplication::setApplicationVersion(QStringLiteral(QRQDELTA_VERSION));  // read back by the About box
    // Wayland's app_id: the compositor finds the icon through the .desktop file
    QGuiApplication::setDesktopFileName(config::PROFILE == "fm" ? QStringLiteral("io.github.korniza.qrqdelta") : QStringLiteral("io.github.korniza.qrqdelta.hf"));
    QIcon icon;  // packaging/icons.qrc
    icon.addFile(QStringLiteral(":/qrq-delta-48.png"));
    icon.addFile(QStringLiteral(":/qrq-delta-256.png"));
    QApplication::setWindowIcon(icon);
    const auto store = app::open_config(argc, argv);  // shared with qrq-delta-hf-web and qrq-delta-hf-host
    const std::string prog = config::brand("qrq-delta-hf-gui");
    const app::Args a = app::parse(argc, argv, gui::load_settings(*store), prog.c_str());
    if (a.list_modes || a.list_audio_devices || a.list_rigs)
        app::usage_error(config::brand("--list-modes, --list-audio-devices and --list-rigs are qrq-delta-hf-host's"), prog.c_str());
    const auto level = app::parse_level(a.log_level);
    if (!level) {
        std::fprintf(stderr, "%s: Unknown level: '%s'\n", prog.c_str(), a.log_level.c_str());
        return 1;
    }
    app::g_level = *level;
    app::install_arq_log();
    app::open_log(a);
    app::quit_on_signals();
    gui::theme::apply(qapp, gui::theme::appearance_from(store->value(QStringLiteral("gui/appearance")).toString()));
    app::set_language(*store);
    std::unique_ptr<gui::MainWindow> w;
    // Again in another language: every word of a window is asked for as it is made.
    const std::function<void(app::Args, std::optional<gui::SetupWizard::Step>)> open = [&](app::Args args, std::optional<gui::SetupWizard::Step> step) {
        w.reset();  // its station with it: the ports and the sound card are free again
        app::set_language(*store);
        w = std::make_unique<gui::MainWindow>(std::move(args), *store);
        if (step) w->start_setup(*step);
        w->reopen = [&](std::optional<gui::SetupWizard::Step> at) {
            const app::Args now = w->station().args();
            QTimer::singleShot(0, &qapp, [&open, now, at] { open(now, at); });  // not from inside the window that goes
        };
        w->show();
    };
    open(a, app::first_start(a, *store) ? std::optional(gui::SetupWizard::LANGUAGE) : std::nullopt);
    QTimer quit_check;  // a signal quits like closing the window: the station stops, PTT off
    QObject::connect(&quit_check, &QTimer::timeout, [] {
        if (app::quit_requested()) QApplication::quit();
    });
    quit_check.start(100);
    return QApplication::exec();
}
