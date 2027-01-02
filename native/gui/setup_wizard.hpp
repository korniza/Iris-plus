// The first start: four questions (docs/files.md). The language, the
// callsign, the radio, and a test of it. Opened again from the Menu, and at
// its test from a transfer that nobody answered.
#pragma once

#include <QJsonObject>
#include <QString>
#include <QWidget>

#include <chrono>
#include <deque>
#include <functional>
#include <future>
#include <optional>
#include <utility>

#include "app/options.hpp"
#include "app/radio_setup.hpp"

class QLabel;
class QPushButton;
class QSettings;
class QTimer;
class QVBoxLayout;

namespace qrqdelta::app {
class Station;
}

namespace qrqdelta::gui {

class SetupWizard : public QWidget {
    Q_OBJECT

public:
    enum Step { LANGUAGE = 1, CALL, RADIO, TEST };

    struct Window {  // what it asks of the main window
        std::function<app::Station*()> station;
        std::function<void(const app::Args&)> apply;  // saved already: run with these
        std::function<void()> language_changed;       // the rest of the window has the old one's words
        std::function<void()> done;
    };
    SetupWizard(QSettings& store, Window window, Step step = LANGUAGE, QWidget* parent = nullptr);

    Step step() const { return step_; }
    std::function<std::optional<app::Cable>()> find_cable;  // app::find_cable, but for a test

private:
    void show_step(Step s);
    void build_language();
    void build_call();
    void build_radio();
    void build_test();
    void foot(const QString& next, bool back, bool primary = true);
    void next();
    void look_for_cable();
    void test();
    void poll_test();
    void answered(bool lit);

    QSettings& store_;
    Window window_;
    Step step_;
    bool opened_at_test_;
    QWidget* body_ = nullptr;
    QVBoxLayout* top_ = nullptr;
    QPushButton* next_ = nullptr;

    QString language_, call_, name_, radio_;
    bool flat_ = false;
    std::optional<app::Cable> cable_;
    QLabel *error_ = nullptr, *cable_text_ = nullptr, *cable_note_ = nullptr;
    // the test
    std::future<void> keyed_;
    QTimer* timer_;
    std::deque<std::pair<std::chrono::steady_clock::time_point, double>> peaks_;
    QLabel *sound_mark_ = nullptr, *sound_text_ = nullptr, *light_mark_ = nullptr, *light_text_ = nullptr, *light_note_ = nullptr;
    QPushButton *yes_ = nullptr, *no_ = nullptr, *again_ = nullptr;
};

}  // namespace qrqdelta::gui
