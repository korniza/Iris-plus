// data2g-gui's one window: the station's status over a Station runtime
// (app/station.hpp, the same one data2g-host runs), polled by a QTimer from
// its snapshots and atomics, as SSTVAE's rx_panel polls its decoder. Nothing
// here waits on the engine.
//
// The Files page (files_page.hpp, docs/files.md; FM, unless turned off) is the
// one shown first, alone: its header has the Menu button and no pages, and the
// pages below are in that menu. The first start shows the setup wizard
// (setup_wizard.hpp) in place of everything.
//
// A header (the name, the pages, the callsign, BUSY and TX) over three pages,
// as the web page has them:
// Modem: the link state and Abort; the RX waterfall, the input level and the
// last burst's constellation; throughput and SNR; the mode and the mode ladder
// (app/mode_ladder.hpp); the received-burst log.
// Monitor: every burst heard and sent as a packet dump, while its check box is
// on, whether the page shows or not.
// Settings: SettingsDialog, as a page. Save writes QSettings and applies them:
// live where the station can (app::LIVE_SETTINGS), else by a restart. Changes
// not saved stay while another page shows.
// The status bar has the station's ports and the audio counters.
// The menus (File: Settings, Sounding on HF, Quit; Help) are a menu bar on
// macOS and a button in the header elsewhere, without Settings there: its page
// has a button of its own beside it.
#pragma once

#include <QMainWindow>
#include <QStringList>

#include <array>
#include <chrono>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "app/files.hpp"
#include "app/mode_ladder.hpp"
#include "app/station.hpp"
#include "settings_dialog.hpp"  // Announce
#include "setup_wizard.hpp"     // its steps

class QCheckBox;
class QColor;
class QMenu;
class QLabel;
class QPushButton;
class QSettings;
class QStackedWidget;
class QTimer;
class QTableWidget;

namespace data2g::gui {

class ConstellationPlot;
class FilesPage;
class ModeLadderView;
class MonitorPage;
class SoundingDialog;
class Waterfall;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    static constexpr int MAX_LOG_ROWS = 500;

    // Starts a station with `args`; `store` is where settings are saved.
    MainWindow(app::Args args, QSettings& store, QWidget* parent = nullptr);
    ~MainWindow() override;

    // Stops the station and starts one with `a`; a failure is shown, not thrown.
    void restart(const app::Args& a);
    void apply_settings(const app::Args& a);  // Station::update, or restart() when it can't
    void append_bursts(const std::vector<app::BurstLogEntry>& bursts);  // public so a test can drive the burst log
    const app::Station& station() const { return *station_; }
    void fill_waterfall_menu(QMenu& menu);  // its speeds and Clear CLIP; public so a test can read it
    const QString& last_announcement() const { return last_announcement_; }  // for a test
    void set_announce(Announce a);  // and saves it
    void set_appearance(theme::Appearance a);  // and saves it

    // The setup wizard, over every page until it is done.
    void start_setup(SetupWizard::Step step = SetupWizard::LANGUAGE);
    // Whether a start with these settings is a first one: no callsign, and the wizard never finished.
    static bool first_start(const app::Args& a, const QSettings& store);
    // The language changed: this window has the old one's words, and its owner makes another (at `step` of the wizard, if any).
    std::function<void(std::optional<SetupWizard::Step> step)> reopen;
    FilesPage* files_page() const { return files_page_; }  // null: turned off
    app::Files* files() const { return files_.get(); }

    // What screen readers were last told about (docs/ui-guidelines.md section 3).
    struct Said {
        bool polled = false, running = false, busy = false, tx = false;
        QString link;
    };
    // What changed from `was` to `now` that `level` says to tell, as one
    // announcement ("" for nothing). `error`: why the modem stopped.
    static QString news(const Said& was, const Said& now, Announce level, const QString& error);

public Q_SLOTS:
    void poll();  // a slot so a test can drive it
    void open_settings();
    void open_sounding();  // HF: sends an over-the-air sounding (docs/sounding.md)
    void open_monitor();  // turns monitoring on and shows its page
    void show_about();
    void open_log_folder();

protected:
    void moveEvent(QMoveEvent* e) override;
    void resizeEvent(QResizeEvent* e) override;
    void changeEvent(QEvent* e) override;  // the system's light or dark: the icons follow
    void closeEvent(QCloseEvent* e) override;  // asks, with settings not saved

private:
    enum Page { MODEM, MONITOR, SETTINGS, FILES, PAGES };
    static constexpr int SETUP = PAGES;  // the wizard, after them: no button
    // A number on the Modem page: what it is, its unit, and the line under it.
    struct Stat {
        QString title;
        QLabel *value = nullptr, *unit = nullptr, *more = nullptr;
    };
    void build_menu();
    QWidget* build_header();
    void tint_icons();
    void show_page(Page page);
    void close_settings();
    void show_header(int page);
    void set_files(bool on);
    Page home() const { return files_page_ ? FILES : MODEM; }
    void set_lamp(QLabel* lamp, bool lit, const QColor& color);
    // To screen readers, politely (Qt 6.8 and later; recorded either way).
    void announce(const QString& text);

    QSettings& store_;
    std::unique_ptr<app::Files> files_;  // outlives the stations: restart() gives it each
    std::unique_ptr<app::Station> station_;
    QString error_;
    QTimer* geometry_changed_ = nullptr;  // running: the window moved or resized and that is not saved yet
    Waterfall* waterfall_;
    ConstellationPlot* constellation_;
    QStackedWidget* pages_;
    std::array<QPushButton*, PAGES> nav_{};
    std::array<QString, PAGES> nav_text_;
    QPushButton* menu_button_ = nullptr;  // not on macOS
    QLabel *call_, *link_, *detail_, *mode_, *ladder_text_, *busy_, *ptt_, *counters_, *status_;
    QLabel* dial_;  // shown only with --rig-poll-interval
    Stat rx_, tx_, snr_;
    app::ModeLadder ladder_;
    ModeLadderView* ladder_view_;
    QPushButton* abort_;  // enabled while a session is under way
    QTableWidget* log_ = nullptr;
    MonitorPage* monitor_;  // fed while monitoring_ is checked
    QCheckBox* monitoring_;  // the Monitor page's
    FilesPage* files_page_ = nullptr;
    SetupWizard* setup_ = nullptr;
    std::vector<QAction*> simple_actions_;  // the Menu button's, while the header has no pages
    QWidget* settings_page_;
    SettingsDialog* settings_ = nullptr;  // in settings_page_, while open
    SoundingDialog* sounding_;  // made hidden with this window; polled while shown
    struct Sample {
        std::chrono::steady_clock::time_point t;
        std::int64_t rx, tx;
    };
    std::deque<Sample> samples_;  // throughput over the stats interval
    Said said_;  // the link state, BUSY, TX and whether the modem runs, at the last poll
    Announce announce_level_;
    QString last_announcement_;
};

}  // namespace data2g::gui
