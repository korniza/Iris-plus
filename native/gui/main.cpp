// qrq-delta-hf-gui: the station of qrq-delta-hf-host with a status window and a
// settings dialog. Settings come from the config file (app::open_config),
// then qrq-delta-hf-host's flags on the command line override them for this run.

#include <QApplication>
#include <QIcon>
#include <QSettings>
#include <QTimer>

#include <clocale>
#include <cstdio>

#include "app/log_dir.hpp"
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
    gui::MainWindow w(a, *store);
    w.show();
    QTimer quit_check;  // a signal quits like closing the window: the station stops, PTT off
    QObject::connect(&quit_check, &QTimer::timeout, [] {
        if (app::quit_requested()) QApplication::quit();
    });
    quit_check.start(100);
    return QApplication::exec();
}
