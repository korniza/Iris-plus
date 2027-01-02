#include "main_window.hpp"

#include <QAccessible>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QColor>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QShortcut>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTableWidget>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <initializer_list>
#include <utility>

#include "config/brand.hpp"
#include "app/language.hpp"
#include "app/log_dir.hpp"
#include "app/radio_setup.hpp"
#include "arq/modes.hpp"
#include "generated/config.hpp"
#include "arq/session.hpp"
#include "arq/sounding.hpp"
#include "monitor/monitor.hpp"
#ifdef DATA2G_HAVE_RIG
#include "rig/hamlib/hamlib.hpp"  // hamlib_version
#endif
#include "colors.hpp"
#include "settings_dialog.hpp"
#include "constellation.hpp"
#include "files_page.hpp"
#include "mode_ladder_view.hpp"
#include "theme.hpp"
#include "waterfall.hpp"
#include "widgets.hpp"

namespace data2g::gui {

namespace {
constexpr const char* SETTINGS_ACTION = "settings";  // the object name of File > Settings

QString qs(const std::string& s) { return QString::fromStdString(s); }

QString link_text(const app::LinkStatus& l) {
    using arq::SessionState;
    const QString peer = qs(l.peer);
    switch (l.state) {
        case SessionState::LISTEN: return QObject::tr("Listening");
        case SessionState::CONNECTING: return QObject::tr("Connecting to %1").arg(peer);
        case SessionState::CONNECTED: return QObject::tr("Connected to %1").arg(peer);
        case SessionState::DISCONNECTING: return QObject::tr("Disconnecting from %1").arg(peer);
        default: return QObject::tr("Not listening");  // idle, closed
    }
}

QString bytes_text(std::int64_t n) {
    return n < 10000 ? QObject::tr("%1 B").arg(n) : QObject::tr("%1 kB").arg(static_cast<double>(n) / 1000.0, 0, 'f', 1);
}

// A rate as its number and unit: "96", "bps"; "7.3", "kbps".
std::pair<QString, QString> rate_text(double bps) {
    return bps < 999.5 ? std::pair(QString::number(bps, 'f', 0), QObject::tr("bps")) : std::pair(QString::number(bps / 1000.0, 'f', 1), QObject::tr("kbps"));
}

QLabel* dim(QLabel* l) {
    l->setProperty("dim", true);  // theme.cpp's style sheet
    return l;
}

// Before a burst's result, as the web page's: a dot for OK, a square for some of it, a ring for none. The words say it too.
enum class Mark { OK, SOME, NONE };
constexpr int MARK_ROLE = Qt::UserRole;  // in its table item, to draw it again in other colours

Mark mark_of(const app::BurstLogEntry& b) {
    if (b.lost || b.another || !b.decoded) return Mark::NONE;
    return b.failed ? Mark::SOME : Mark::OK;
}

QIcon result_mark(Mark m, const QPalette& palette) {
    constexpr int SIDE = 10, SCALE = 2;
    const theme::Colors& c = theme::colors(palette);
    QPixmap pix(SIDE * SCALE, SIDE * SCALE);
    pix.setDevicePixelRatio(SCALE);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF box(1, 1, SIDE - 2, SIDE - 2);
    if (m == Mark::NONE) {
        p.setPen(QPen(c.dim, 1.5));
        p.drawEllipse(box.adjusted(0.5, 0.5, -0.5, -0.5));
    } else if (m == Mark::SOME) {
        p.fillRect(box, c.warn);
    } else {
        p.setPen(Qt::NoPen);
        p.setBrush(colors::good(colors::dark_background(palette)));
        p.drawEllipse(box);
    }
    return QIcon(pix);
}

QStringList names(const std::vector<audio::DeviceInfo>& devs) {
    QStringList out;
    for (const auto& d : devs) out << qs(d.name);
    return out;
}

}  // namespace

// The Monitor page: every burst heard, and every one we send (in colors::own), as a packet dump,
// in a terminal-style scrolling view. It stays dark in a light theme, as the
// waterfall does, on purpose: grey on it is 13.7:1, our orange 9.2:1. Data sent
// again (ours or theirs) is a darker grey, 5.8:1, and labelled resent. Fed
// while monitoring is on, shown or not: opened, its scrollback is complete.
class MonitorPage : public QWidget {
public:
    static constexpr std::size_t MAX_DUMPS = 1000;  // kept to re-render on a format change

    explicit MonitorPage(QWidget* parent = nullptr) : QWidget(parent) {
        setObjectName(QStringLiteral("monitor"));
        auto* top = new QVBoxLayout(this);
        top->setContentsMargins(20, 16, 20, 16);
        top->setSpacing(12);
        auto* bar = new QHBoxLayout;
        bar->setSpacing(14);
        monitoring = new QCheckBox(tr("Monitor &packets"));
        monitoring->setObjectName(QStringLiteral("monitoring"));
        monitoring->setToolTip(tr("Decode every burst heard and sent, whoever it is for, into the log below, shown or not"));
        format_ = new QComboBox;
        format_->setObjectName(QStringLiteral("monitor_format"));
        format_->addItems({tr("Text"), tr("Hex dump")});
        auto* clear = new QPushButton(tr("&Clear"));
        auto* payloads = new QLabel(tr("Pa&yloads"));
        payloads->setBuddy(format_);
        follow = new QCheckBox(tr("Fo&llow other stations' sessions"));
        follow->setObjectName(QStringLiteral("follow"));
        follow->setToolTip(tr("Also look for the bursts that other stations' sessions send without a start signal. Uses much more CPU. Paused during your own session."));
        follow->setVisible(config::PROFILE == "hf");  // FM bursts have no start signal to leave out
        bar->addWidget(monitoring);
        bar->addWidget(follow);
        bar->addStretch();
        bar->addWidget(payloads);
        bar->addWidget(format_);
        bar->addWidget(clear);
        top->addLayout(bar);
        view_ = new QPlainTextEdit;
        view_->setObjectName(QStringLiteral("monitor_text"));
        view_->setAccessibleName(tr("Monitor"));
        view_->setReadOnly(true);
        view_->setLineWrapMode(QPlainTextEdit::NoWrap);
        view_->setMaximumBlockCount(50000);
        view_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        view_->setStyleSheet(QStringLiteral("QPlainTextEdit { background: %1; color: #d8d8d8; border: 2px solid transparent; border-radius: 10px; padding: 8px; }"
                                            "QPlainTextEdit:focus { border-color: %2; }")
                                 .arg(theme::scope().name(), theme::colors(true).accent.name()));
        top->addWidget(view_);
        connect(format_, &QComboBox::currentIndexChanged, this, [this] {
            view_->clear();
            for (const auto& d : dumps_) append(d);
            view_->moveCursor(QTextCursor::End);
        });
        connect(clear, &QPushButton::clicked, this, [this] {
            dumps_.clear();
            view_->clear();
        });
    }

    QCheckBox* monitoring;  // MainWindow's to wire, as follow: it has the station
    QCheckBox* follow;

    void add(std::vector<monitor::Dump> dumps) {
        for (auto& d : dumps) {
            append(d);
            dumps_.push_back(std::move(d));
            if (dumps_.size() > MAX_DUMPS) dumps_.pop_front();
        }
    }

private:
    // As appendPlainText: a block of its own after the last, the view
    // following the end while it is scrolled there.
    void append(const monitor::Dump& d) {
        QScrollBar* bar = view_->verticalScrollBar();
        const bool at_end = bar->value() == bar->maximum();
        QTextCursor c(view_->document());
        c.movePosition(QTextCursor::End);
        if (!view_->document()->isEmpty()) c.insertBlock();
        const auto fmt = format_->currentIndex() == 1 ? monitor::Format::HEX : monitor::Format::TEXT;
        for (const auto& p : monitor::render_parts(d, fmt)) {
            QTextCharFormat f;
            if (p.resent) f.setForeground(colors::resent());
            else if (d.tx) f.setForeground(colors::own(true));  // on the view's black
            c.insertText(qs(p.text), f);
        }
        if (at_end) bar->setValue(bar->maximum());
    }

    QComboBox* format_;
    QPlainTextEdit* view_;
    std::deque<monitor::Dump> dumps_;
};

// Sends an over-the-air sounding (docs/sounding.md) on the running station. Modeless, so the waterfall and TX lamp
// stay in view; closing it leaves a sounding on the air, and it says so when opened again.
class SoundingDialog : public QDialog {
public:
    using Station = std::function<app::Station&()>;

    SoundingDialog(Station station, QWidget* parent) : QDialog(parent), station_(std::move(station)) {
        setWindowTitle(tr("Sounding"));
        setObjectName(QStringLiteral("sounding"));
        auto* top = new QVBoxLayout(this);
        auto* about = new QLabel(tr("Sends every mode of the chosen bands, with a CW ID before and after, for another station to "
                                    "record and analyze. Choose a clear frequency."));
        about->setWordWrap(true);
        top->addWidget(about);
        auto* form = new QFormLayout;
        bands_ = new QComboBox;
        bands_->setObjectName(QStringLiteral("sounding_bands"));
        bands_->addItem(tr("Narrow (n4, n10, c8r50, c16r25, c8w50)"), QStringLiteral("narrow"));
        bands_->addItem(tr("Wide (w, w48, c32r62)"), QStringLiteral("wide"));
        bands_->addItem(tr("All"), QStringLiteral("all"));
        form->addRow(tr("&Bands"), bands_);
        repeats_ = new QSpinBox;
        repeats_->setObjectName(QStringLiteral("sounding_repeats"));
        repeats_->setRange(1, arq::sounding::MAX_ROUNDS);
        repeats_->setValue(arq::sounding::ROUNDS);
        form->addRow(tr("&Repeats"), repeats_);
        unkey_ = new QCheckBox(tr("&Unkey between bursts"));
        unkey_->setObjectName(QStringLiteral("sounding_unkey"));
        form->addRow(unkey_);
        auto* hint = new QLabel(tr("For a radio that can't stay keyed for the whole sounding."));
        hint->setWordWrap(true);
        form->addRow(hint);
        duration_ = new QLabel;
        duration_->setObjectName(QStringLiteral("sounding_duration"));
        form->addRow(tr("Duration"), duration_);
        top->addLayout(form);
        state_ = new QLabel;
        state_->setObjectName(QStringLiteral("sounding_state"));
        state_->setWordWrap(true);
        top->addWidget(state_);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
        send_ = buttons->addButton(tr("&Send"), QDialogButtonBox::ActionRole);
        send_->setObjectName(QStringLiteral("sounding_send"));
        top->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(bands_, &QComboBox::currentIndexChanged, this, [this] { refresh(); });
        connect(repeats_, &QSpinBox::valueChanged, this, [this] { refresh(); });
        connect(send_, &QPushButton::clicked, this, [this] {
            if (sending_) station_().cancel_sounding();
            else station_().start_sounding(bands_->currentData().toString().toStdString(), repeats_->value(), unkey_->isChecked());
        });
    }

    void refresh() {
        const auto s = station_().sounding();
        sending_ = s.sending && station_().running();
        send_->setText(sending_ ? tr("Ca&ncel") : tr("&Send"));
        for (QWidget* w : std::initializer_list<QWidget*>{bands_, repeats_, unkey_}) w->setEnabled(!sending_);
        const int n = qRound(station_().sounding_seconds(bands_->currentData().toString().toStdString(), repeats_->value()));
        duration_->setText(tr("%1 min %2 s").arg(n / 60).arg(n % 60));
        state_->setText(sending_              ? tr("Sending: %1 of %2").arg(clock(s.elapsed_s), clock(s.total_s))
                        : s.refused.empty() ? tr("Not sending")
                                            : tr("Not sent: %1.").arg(qs(s.refused)));
    }

private:
    static QString clock(double s) {
        const int n = qRound(s);
        return QStringLiteral("%1:%2").arg(n / 60).arg(n % 60, 2, 10, QLatin1Char('0'));
    }
    Station station_;
    QComboBox* bands_;
    QSpinBox* repeats_;
    QCheckBox* unkey_;
    QLabel *duration_, *state_;
    QPushButton* send_;
    bool sending_ = false;
};

MainWindow::MainWindow(app::Args args, QSettings& store, QWidget* parent)
    : QMainWindow(parent), store_(store), announce_level_(announce_from(store.value(QStringLiteral("gui/announce")).toString())) {
    setWindowTitle(QString::fromStdString(std::string(config::NAME)));
    build_menu();
    auto* central = new QWidget;
    auto* outer = new QVBoxLayout(central);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(build_header());
    pages_ = new QStackedWidget;
    outer->addWidget(pages_, 1);

    auto* modem = new QWidget;
    auto* top = new QVBoxLayout(modem);
    top->setContentsMargins(20, 16, 20, 16);
    top->setSpacing(14);

    // the session: its state, its bandwidth and the dial under it, Abort
    const auto label = [](const char* name) {
        auto* v = new QLabel(QStringLiteral("-"));
        v->setObjectName(QLatin1String(name));
        v->setTextInteractionFlags(Qt::TextSelectableByMouse);
        return v;
    };
    auto* session = new QHBoxLayout;
    auto* state = new QVBoxLayout;
    state->setSpacing(2);
    link_ = label("link_state");
    scale_font(link_, 1.7, true);
    detail_ = dim(label("link_detail"));
    dial_ = dim(label("dial"));
    auto* under = new QHBoxLayout;
    under->setSpacing(16);
    under->addWidget(detail_);
    under->addWidget(dial_);
    under->addStretch();
    state->addWidget(link_);
    state->addLayout(under);
    session->addLayout(state, 1);
    abort_ = new QPushButton(tr("&Abort"));
    abort_->setObjectName(QStringLiteral("abort"));
    abort_->setToolTip(tr("Drop the session at once; the application is told DISCONNECTED, and one short burst tells the other station"));
    abort_->setEnabled(false);
    connect(abort_, &QPushButton::clicked, this, [this] { station_->abort_session(); });
    session->addWidget(abort_);
    top->addLayout(session);

    waterfall_ = new Waterfall;
    waterfall_->set_source([this](std::size_t n, std::uint64_t* total, bool* tx) {
        return station_ ? station_->input_tail(n, total, tx) : std::vector<double>{};
    });
    // Audio arrives in 0.1 s engine blocks, so 10 fps is the most rows there are.
    waterfall_->set_fps(store_.value(QStringLiteral("gui/waterfall_fps"), 10).toInt());
    waterfall_->setContextMenuPolicy(Qt::CustomContextMenu);
    // A right-click, or the menu key or Shift+F10 with the waterfall focused.
    connect(waterfall_, &QWidget::customContextMenuRequested, this, [this](const QPoint& at) {
        QMenu menu;
        fill_waterfall_menu(menu);
        menu.exec(waterfall_->mapToGlobal(at));
    });
    constellation_ = new ConstellationPlot;
    constellation_->setObjectName(QStringLiteral("constellation"));
    auto* scope = new QHBoxLayout;
    scope->setSpacing(10);
    scope->addWidget(waterfall_, 1);
    scope->addWidget(constellation_);
    top->addLayout(scope, 5);

    // the numbers, then the mode ladder
    auto* stats = new QHBoxLayout;
    stats->setSpacing(26);
    const auto stat = [&](const char* name, const QString& title) {
        auto* box = new QVBoxLayout;
        box->setSpacing(1);
        Stat st;
        st.title = title;
        box->addWidget(dim(new QLabel(title)));
        auto* number = new QHBoxLayout;
        number->setSpacing(5);
        st.value = label(name);
        scale_font(st.value, 2.2, true);
        st.unit = dim(new QLabel);
        number->addWidget(st.value, 0, Qt::AlignBaseline);
        number->addWidget(st.unit, 0, Qt::AlignBaseline);
        number->addStretch();
        box->addLayout(number);
        // as wide as the widest number, so that nothing beside it moves
        box->addStrut(QFontMetrics(st.value->font()).horizontalAdvance(QStringLiteral("00.0")) + 5 + st.unit->fontMetrics().horizontalAdvance(tr("kbps")));
        st.more = dim(new QLabel(QStringLiteral("-")));
        box->addWidget(st.more);
        box->addStretch();
        stats->addLayout(box);
        return st;
    };
    rx_ = stat("throughput_rx", tr("Received"));
    tx_ = stat("throughput_tx", tr("Sent"));
    snr_ = stat("snr", tr("SNR"));
    auto* ladder = new QVBoxLayout;
    auto* in_use = new QHBoxLayout;
    in_use->setSpacing(10);
    mode_ = label("mode");
    mode_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    ladder_text_ = dim(new QLabel);
    in_use->addWidget(dim(new QLabel(tr("Mode"))));
    in_use->addWidget(mode_, 1);
    in_use->addWidget(ladder_text_);
    ladder_view_ = new ModeLadderView;
    ladder->addLayout(in_use);
    ladder->addWidget(ladder_view_, 1);
    stats->addLayout(ladder, 1);
    top->addLayout(stats);

    monitor_ = new MonitorPage;
    monitoring_ = monitor_->monitoring;
    monitoring_->setChecked(store_.value(QStringLiteral("gui/monitoring"), false).toBool());
    connect(monitoring_, &QCheckBox::toggled, this, [this](bool on) {
        store_.setValue(QStringLiteral("gui/monitoring"), on);
        monitor_->follow->setEnabled(on);
        station_->set_monitor(on, monitor_->follow->isChecked());
    });
    monitor_->follow->setChecked(store_.value(QStringLiteral("gui/follow_sessions"), false).toBool());
    monitor_->follow->setEnabled(monitoring_->isChecked());
    connect(monitor_->follow, &QCheckBox::toggled, this, [this](bool on) {
        store_.setValue(QStringLiteral("gui/follow_sessions"), on);
        station_->set_monitor(monitoring_->isChecked(), on);
    });
    sounding_ = new SoundingDialog([this]() -> app::Station& { return *station_; }, this);

    log_ = new QTableWidget(0, 5);
    log_->setObjectName(QStringLiteral("burst_log"));
    log_->setHorizontalHeaderLabels({tr("Time"), tr("From"), tr("Mode"), tr("SNR (dB)"), tr("Result")});
    log_->setAccessibleName(tr("Burst log"));
    log_->horizontalHeader()->setStretchLastSection(true);
    log_->horizontalHeader()->setHighlightSections(false);
    log_->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    log_->horizontalHeaderItem(3)->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    log_->setShowGrid(false);
    log_->setIconSize(QSize(10, 10));
    {
        // Each column as wide as its widest cell (the longest mode name), Result taking what is left.
        const QFontMetrics fm = log_->fontMetrics();
        const int pad = 3 * fm.horizontalAdvance(QLatin1Char('M'));
        int mode_w = 0;
        for (const arq::Mode& m : arq::modes()) mode_w = std::max(mode_w, fm.horizontalAdvance(tr("%1 x%2").arg(qs(std::string(m.name))).arg(99)));
        const auto fit = [&](int col, int text_w) {
            const int header_w = log_->horizontalHeader()->fontMetrics().horizontalAdvance(log_->horizontalHeaderItem(col)->text());
            log_->setColumnWidth(col, std::max(text_w, header_w) + pad);
        };
        fit(0, fm.horizontalAdvance(QStringLiteral("00:00:00")));
        fit(1, fm.horizontalAdvance(QStringLiteral("WA1WWW-15")));
        fit(2, mode_w);
        fit(3, fm.horizontalAdvance(QStringLiteral("-00.0")));
    }
    log_->verticalHeader()->setVisible(false);
    log_->verticalHeader()->setDefaultSectionSize(log_->fontMetrics().height() + 14);
    log_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    log_->setSelectionBehavior(QAbstractItemView::SelectRows);
    top->addWidget(log_, 5);

    settings_page_ = new QWidget;
    (new QVBoxLayout(settings_page_))->setContentsMargins(0, 0, 0, 0);
    pages_->addWidget(modem);  // in Page's order
    pages_->addWidget(monitor_);
    pages_->addWidget(settings_page_);
    setCentralWidget(central);
    status_ = dim(new QLabel);
    status_->setObjectName(QStringLiteral("station_state"));
    status_->setContentsMargins(14, 4, 0, 4);
    status_->setMinimumWidth(1);  // a long one is cut short, not the window's width
    counters_ = dim(label("audio_counters"));
    counters_->setContentsMargins(0, 4, 14, 4);
    statusBar()->setSizeGripEnabled(false);
    statusBar()->addWidget(status_, 1);
    statusBar()->addPermanentWidget(counters_);
    resize(980, 740);
    restoreGeometry(store_.value(QStringLiteral("gui/geometry")).toByteArray());
    // Saved soon after each move or resize, not at close: the client that
    // started the modem may end it without closing the window.
    geometry_changed_ = new QTimer(this);
    geometry_changed_->setSingleShot(true);
    geometry_changed_->setInterval(500);
    connect(geometry_changed_, &QTimer::timeout, this, [this] {
        store_.setValue(QStringLiteral("gui/geometry"), saveGeometry());
        store_.sync();
    });

    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &MainWindow::poll);
    timer->start(200);
    set_files(config::PROFILE == "fm" && store_.value(QLatin1String(app::FILES_KEY), true).toBool());
    restart(args);
    show_page(home());
}

MainWindow::~MainWindow() {
    if (files_) files_->detach();  // the station goes first
}

bool MainWindow::first_start(const app::Args& a, const QSettings& store) {
    return config::PROFILE == "fm" && !a.mycall && !store.value(QLatin1String(app::SETUP_KEY), false).toBool();
}

// The Files page, with what is behind it, made or taken away. A station made later is attached by restart().
void MainWindow::set_files(bool on) {
    if (on == (files_page_ != nullptr)) return;
    if (!on) {
        files_->detach();
        pages_->removeWidget(files_page_);
        files_page_->deleteLater();
        files_page_ = nullptr;
        files_.reset();
    } else {
        files_ = std::make_unique<app::Files>(app::default_files_dir(store_), app::default_received_dir(store_));
        files_->my_name = [this] { return store_.value(QLatin1String(app::NAME_KEY)).toString(); };
        files_page_ = new FilesPage(*files_);
        files_page_->test_radio = [this] { start_setup(SetupWizard::TEST); };
        files_page_->announce = [this](const QString& text) {
            if (announce_level_ != Announce::OFF) announce(text);
        };
        files_->changed = [this] {
            const bool asked = files_page_->asking();
            files_page_->refresh(error_);
            if (!files_page_->asking() || asked) return;
            if (!setup_ && !settings_) show_page(FILES);  // a station waits for an answer
            QApplication::alert(this);
        };
        pages_->insertWidget(FILES, files_page_);
    }
    nav_[FILES]->setVisible(on);
}

void MainWindow::start_setup(SetupWizard::Step step) {
    if (setup_) return;
    setup_ = new SetupWizard(store_, {[this] { return station_.get(); },
                                      [this](const app::Args& a) { apply_settings(a); },
                                      [this] {
                                          if (reopen) return reopen(setup_->step());
                                      },
                                      [this] {
                                          SetupWizard* done = std::exchange(setup_, nullptr);
                                          pages_->removeWidget(done);
                                          done->deleteLater();
                                          show_page(home());
                                      }}, step);
    pages_->addWidget(setup_);
    pages_->setCurrentWidget(setup_);
    show_header(SETUP);
}

// The logo and name, the pages, and what is true whatever the page: the callsign, BUSY and TX.
QWidget* MainWindow::build_header() {
    auto* header = new QWidget;
    header->setObjectName(QStringLiteral("header"));
    header->setAttribute(Qt::WA_StyledBackground);
    auto* row = new QHBoxLayout(header);
    row->setContentsMargins(20, 9, 20, 9);
    row->setSpacing(6);
    if (const QIcon logo = QApplication::windowIcon(); !logo.isNull()) {
        constexpr int LOGO = 30;
        auto* l = new QLabel;
        l->setPixmap(logo.pixmap(QSize(LOGO, LOGO), devicePixelRatioF()));
        row->addWidget(l);
    }
    auto* name = new QLabel(windowTitle());
    scale_font(name, 1.2, true);
    row->addWidget(name);
    row->addSpacing(14);
    auto* group = new QButtonGroup(this);
    // "&Modem" and so on: Alt and the letter, and Ctrl (Cmd on macOS) and the page's number. Settings has a form of its own
    // with letters of its own, so the letters go while it shows (show_page).
    const std::pair<const char*, QString> buttons[] = {{"modem", tr("&Modem")}, {"monitor", tr("M&onitor")}, {"settings", tr("&Settings")}, {"files", tr("F&iles")}};
    for (const int i : {int(FILES), int(MODEM), int(MONITOR), int(SETTINGS)}) {  // the file page first; the numbers stay the others'
        auto* b = new QPushButton(buttons[i].second);
        b->setObjectName(QStringLiteral("page_") + QLatin1String(buttons[i].first));
        b->setProperty("nav", true);
        b->setProperty("icon_name", QString::fromLatin1(buttons[i].first));
        b->setIconSize(QSize(18, 18));
        b->setCheckable(true);
        b->setChecked(i == MODEM);
        group->addButton(b, i);
        row->addWidget(b);
        nav_[static_cast<std::size_t>(i)] = b;
        nav_text_[static_cast<std::size_t>(i)] = buttons[i].second;
        const QKeySequence key(Qt::CTRL | static_cast<Qt::Key>(Qt::Key_1 + i));
        b->setToolTip(key.toString(QKeySequence::NativeText));
        connect(new QShortcut(key, this), &QShortcut::activated, b, [b] { b->click(); });
    }
    connect(group, &QButtonGroup::idClicked, this, [this](int page) {
        if (page == SETTINGS) open_settings();
        else show_page(static_cast<Page>(page));
    });
    tint_icons();
    row->addStretch();
    call_ = new QLabel;
    call_->setObjectName(QStringLiteral("callsign"));
    scale_font(call_, 1.0, true);
    row->addWidget(call_);
    row->addSpacing(8);
    const auto lamp = [&](const char* object, const QString& text) {
        auto* l = new QLabel(text);
        l->setObjectName(QLatin1String(object));
        l->setAlignment(Qt::AlignCenter);
        l->setMinimumWidth(62);
        scale_font(l, 0.95, true);
        set_lamp(l, false, QColor());
        row->addWidget(l);
        return l;
    };
    busy_ = lamp("busy", tr("BUSY"));
    ptt_ = lamp("ptt", tr("TX"));
    if (!menuBar()->isNativeMenuBar()) {  // the menus, where the system has no menu bar of its own (build_menu)
        row->addSpacing(8);
        menu_button_ = new QPushButton(tr("Me&nu"));
        menu_button_->setObjectName(QStringLiteral("menu"));
        menu_button_->setProperty("menu", true);
        auto* menu = new QMenu(menu_button_);
        for (const int i : {int(MODEM), int(MONITOR), int(SETTINGS)}) {  // the pages, while the header doesn't have them
            QAction* a = menu->addAction(buttons[i].second);
            a->setObjectName(QStringLiteral("menu_") + QLatin1String(buttons[i].first));
            connect(a, &QAction::triggered, nav_[static_cast<std::size_t>(i)], [this, i] { nav_[static_cast<std::size_t>(i)]->click(); });
            simple_actions_.push_back(a);
        }
        for (const QAction* m : menuBar()->actions()) {
            if (!menu->isEmpty()) menu->addSeparator();
            for (QAction* e : m->menu()->actions())
                if (e->objectName() != QLatin1String(SETTINGS_ACTION)) menu->addAction(e);  // the header has its page's button
            connect(menu, &QMenu::aboutToShow, m->menu(), &QMenu::aboutToShow);  // what it updates as it opens
        }
        menu_button_->setMenu(menu);
        row->addWidget(menu_button_);
        for (const QAction* m : menuBar()->actions()) addActions(m->menu()->actions());  // a hidden bar's shortcuts don't work
        menuBar()->hide();
    }
    return header;
}

void MainWindow::tint_icons() {
    for (QPushButton* b : nav_) b->setIcon(theme::icon(b->property("icon_name").toString(), theme::colors(palette())));
}

void MainWindow::changeEvent(QEvent* e) {
    QMainWindow::changeEvent(e);
    if (e->type() != QEvent::PaletteChange || !nav_[0]) return;
    tint_icons();
    for (int row = 0; log_ && row < log_->rowCount(); ++row) {
        QTableWidgetItem* result = log_->item(row, 4);
        result->setIcon(result_mark(static_cast<Mark>(result->data(MARK_ROLE).toInt()), palette()));
    }
}

void MainWindow::show_page(Page page) {
    // settings left as they were: opened anew next time, with the values and devices of then
    if (page != SETTINGS && settings_ && !settings_->changed()) close_settings();
    pages_->setCurrentIndex(page);
    show_header(page);
    for (int i = 0; i < PAGES; ++i) {
        const auto k = static_cast<std::size_t>(i);
        nav_[k]->setChecked(i == page);
        nav_[k]->setText(page == SETTINGS ? QString(nav_text_[k]).remove(QLatin1Char('&')) : nav_text_[k]);
    }
    if (menu_button_) menu_button_->setText(page == SETTINGS ? tr("Menu") : tr("Me&nu"));
}

// The Files page and the wizard have a header without the pages, where the Menu button can have them.
void MainWindow::show_header(int page) {
    const bool simple = page == SETUP || (page == FILES && menu_button_);
    for (int i = 0; i < PAGES; ++i) nav_[static_cast<std::size_t>(i)]->setVisible(!simple && (i != FILES || files_page_));
    if (menu_button_) menu_button_->setVisible(page != SETUP);
    for (QAction* a : simple_actions_) a->setVisible(simple);
    for (QWidget* w : std::initializer_list<QWidget*>{call_, busy_, ptt_}) w->setVisible(page != SETUP);
    statusBar()->setVisible(!simple);
}

void MainWindow::close_settings() {
    settings_->hide();
    settings_->deleteLater();
    settings_ = nullptr;
}

void MainWindow::closeEvent(QCloseEvent* e) {
    // a signal's quit asks nothing: nobody may be there to answer
    if (settings_ && settings_->changed() && !app::quit_requested() &&
        QMessageBox::question(this, tr("Settings"), tr("You have settings that you haven't saved. Close without saving them?")) != QMessageBox::Yes) {
        e->ignore();
        return;
    }
    QMainWindow::closeEvent(e);
}

void MainWindow::moveEvent(QMoveEvent* e) {
    QMainWindow::moveEvent(e);
    if (geometry_changed_ && isVisible()) geometry_changed_->start();
}

void MainWindow::resizeEvent(QResizeEvent* e) {
    QMainWindow::resizeEvent(e);
    if (geometry_changed_ && isVisible()) geometry_changed_->start();
}

void MainWindow::fill_waterfall_menu(QMenu& menu) {
    menu.addSection(tr("Waterfall speed"));
    const int now = store_.value(QStringLiteral("gui/waterfall_fps"), 10).toInt();
    for (int fps : {1, 2, 5, 10}) {
        QAction* a = menu.addAction(tr("%n fps", nullptr, fps));
        a->setCheckable(true);
        a->setChecked(fps == now);
        connect(a, &QAction::triggered, this, [this, fps] {
            store_.setValue(QStringLiteral("gui/waterfall_fps"), fps);
            waterfall_->set_fps(fps);
        });
    }
    menu.addSeparator();
    QAction* clear = menu.addAction(tr("Clear CLIP"));  // as clicking it: a way there without a mouse
    clear->setEnabled(waterfall_->clip_latched());
    connect(clear, &QAction::triggered, waterfall_, &Waterfall::clear_clip);
}

void MainWindow::build_menu() {
    // NoRole on all three is load-bearing on macOS (as in SSTVAE): Qt's Cocoa
    // plugin moves anything whose text looks like Settings, Exit or About into
    // the application menu, which would empty File, and macOS hides an empty
    // menu. The shortcuts are the platform's own (Cmd+, and Cmd+Q on macOS,
    // Ctrl+Q elsewhere), so Settings stays reachable whatever the menu bar does.
    // "\xE2\x80\xA6" is the ellipsis (U+2026) as UTF-8 bytes: MSVC builds without
    // /utf-8, so a literal one would only survive by luck of the code page.
    QMenu* file = menuBar()->addMenu(tr("&File"));
    QAction* settings = file->addAction(tr("&Settings\xE2\x80\xA6"));
    settings->setObjectName(QLatin1String(SETTINGS_ACTION));  // not in the header's Menu button, which stands beside the page's own
    settings->setMenuRole(QAction::NoRole);
    settings->setShortcut(QKeySequence::Preferences);
    connect(settings, &QAction::triggered, this, &MainWindow::open_settings);
    if constexpr (config::PROFILE == "hf") {
        QAction* sounding = file->addAction(tr("S&ounding\xE2\x80\xA6"));
        sounding->setMenuRole(QAction::NoRole);
        connect(sounding, &QAction::triggered, this, &MainWindow::open_sounding);
    }
    if constexpr (config::PROFILE == "fm") {
        QAction* setup = file->addAction(tr("Set up the &radio\xE2\x80\xA6"));
        setup->setObjectName(QStringLiteral("set_up"));
        setup->setMenuRole(QAction::NoRole);
        connect(setup, &QAction::triggered, this, [this] { start_setup(); });
    }
    file->addSeparator();
#ifdef Q_OS_WIN
    QAction* exit = file->addAction(tr("E&xit"));  // each platform's own word
#else
    QAction* exit = file->addAction(tr("&Quit"));
#endif
    exit->setMenuRole(QAction::NoRole);
    exit->setShortcut(QKeySequence::Quit);
    connect(exit, &QAction::triggered, this, &MainWindow::close);

    QMenu* help = menuBar()->addMenu(tr("&Help"));
    QAction* logs = help->addAction(tr("Open &log folder"));
    logs->setObjectName(QStringLiteral("open_log_folder"));
    logs->setMenuRole(QAction::NoRole);
    connect(logs, &QAction::triggered, this, &MainWindow::open_log_folder);
    connect(help, &QMenu::aboutToShow, logs, [this, logs] { logs->setEnabled(station_->args().log_max_kb != 0); });
    QAction* about = help->addAction(QString::fromStdString(config::brand("&About Data2G")));
    about->setMenuRole(QAction::NoRole);
    connect(about, &QAction::triggered, this, &MainWindow::show_about);
}

void MainWindow::open_log_folder() {
    const QString dir = app::log_dir(station_->args());
    if (dir.isEmpty()) return;  // not saving the log to files
    if (!QFileInfo(dir).isDir() || !QDesktopServices::openUrl(QUrl::fromLocalFile(dir)))
        QMessageBox::warning(this, tr("Open log folder"), tr("Can't open the log folder:\n%1").arg(QDir::toNativeSeparators(dir)));
}

void MainWindow::show_about() {
    // Our version first: the number a bug report needs. Hamlib's too, as
    // "which Hamlib" is the first question a rig problem raises.
    QString text = tr("<b>%1 %2</b><br>"
                      "%3<br>"
                      "Created and maintained by %4<br><br>"
                      "A fork of <a href=\"https://github.com/arodland/Data2G\">Data2G</a> by Andrew Rodland, KC2G<br>"
                      "<a href=\"https://github.com/korniza/Iris-plus\">GitHub</a><br><br>")
                       .arg(QString::fromStdString(std::string(config::NAME)), QCoreApplication::applicationVersion(),
                            config::PROFILE == "fm" ? tr("A data modem for VHF/UHF FM.") : tr("An HF data modem."), QString::fromStdString(std::string(config::MAINTAINER)));
#ifdef DATA2G_HAVE_RIG
    text += tr("Hamlib %1<br>").arg(qs(rig::hamlib_version()));
#endif
    text += tr("Qt %1").arg(QString::fromLatin1(qVersion()));
    QMessageBox::about(this, QString::fromStdString(config::brand("About Data2G")), text);
}

void MainWindow::restart(const app::Args& args) {
    if (settings_) settings_->set_station(nullptr);  // the old one's about to go
    if (files_) files_->detach();
    station_.reset();  // stops it: PTT down, ports closed
    samples_.clear();
    error_.clear();
    station_ = std::make_unique<app::Station>(args);
    if (settings_) settings_->set_station(station_.get());
    if (files_) files_->attach(*station_);
    if (const auto bad = app::check(args)) {
        error_ = qs(*bad);
    } else {
        try {
            station_->start();
        } catch (const std::exception& e) {
            error_ = qs(e.what());
            app::log_line(app::ERROR, std::string("station: ") + e.what());
        }
    }
    poll();
}

void MainWindow::set_lamp(QLabel* lamp, bool lit, const QColor& color) {
    lamp->setProperty("lit", lit);
    // Its state in its name, so a screen reader can look a lamp up whenever,
    // announcements of it on or off. Set only on a change: each set is an event.
    const QString name = lit ? tr("%1: on").arg(lamp->text()) : tr("%1: off").arg(lamp->text());
    if (lamp->accessibleName() != name) lamp->setAccessibleName(name);
    const QString style = lit ? QStringLiteral("QLabel { background: %1; color: black; border: 1px solid %1; border-radius: 7px; padding: 4px 8px; }").arg(color.name())
                              : QStringLiteral("QLabel { color: %1; border: 1px solid %1; border-radius: 7px; padding: 4px 8px; }").arg(theme::colors(palette()).dim.name());
    if (lamp->styleSheet() != style) lamp->setStyleSheet(style);
}

void MainWindow::announce(const QString& text) {
    last_announcement_ = text;
#if QT_CONFIG(accessibility) && QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    QAccessibleAnnouncementEvent event(this, text);
    event.setPoliteness(QAccessible::AnnouncementPoliteness::Polite);
    QAccessible::updateAccessibility(&event);
#endif
}

QString MainWindow::news(const Said& was, const Said& now, Announce level, const QString& error) {
    if (!was.polled || level == Announce::OFF) return {};  // the first poll only sets the baseline
    QStringList n;
    if (was.running && !now.running) n << tr("The modem stopped: %1").arg(error);
    if (now.link != was.link) n << now.link;
    if (level == Announce::ALL) {
        if (now.busy != was.busy) n << (now.busy ? tr("BUSY on") : tr("BUSY off"));
        if (now.tx != was.tx) n << (now.tx ? tr("TX on") : tr("TX off"));
    }
    return n.join(QStringLiteral(". "));
}

void MainWindow::set_announce(Announce a) {
    announce_level_ = a;
    store_.setValue(QStringLiteral("gui/announce"), announce_name(a));
}

void MainWindow::set_appearance(theme::Appearance a) {
    const auto key = QStringLiteral("gui/appearance");
    if (a == theme::appearance_from(store_.value(key).toString())) return;
    store_.setValue(key, theme::appearance_name(a));
    theme::choose(a);
}

void MainWindow::poll() {
    auto& s = *station_;
    if (s.failed() && s.running()) {
        s.stop();
        error_ = tr("the engine stopped (see the log)");
    }
    const app::Args& a = s.args();
    const QString call = qs(a.mycall.value_or("NOCALL"));
    call_->setText(call);
    const QString stopped = tr("%1: stopped: %2").arg(call, error_);
    if (!s.running()) {
        status_->setText(stopped);
    } else {
        QStringList on;
        on << tr("VARA %1:%2").arg(qs(a.listen)).arg(a.command_port);
        on << tr("KISS %1:%2").arg(qs(a.listen)).arg(a.kiss_port);
        on << qs(app::audio_text(a));
        const std::string trouble = s.audio_trouble();
        status_->setText(trouble.empty() ? tr("%1 on %2").arg(call, on.join(QStringLiteral(", "))) : tr("%1: %2").arg(call, qs(trouble)));
    }
    status_->setToolTip(status_->text());  // where the window is too narrow for it

    const app::LinkStatus l = s.link();
    const bool connected = l.state == arq::SessionState::CONNECTED;
    abort_->setEnabled(s.running() && (l.state == arq::SessionState::CONNECTING || connected || l.state == arq::SessionState::DISCONNECTING));
    const QString link = link_text(l);
    link_->setText(s.running() ? link : tr("Stopped"));
    detail_->setText(!s.running() ? stopped : connected ? qs(app::bw_text(l.cap)) : QString());
    detail_->setStyleSheet(s.running() ? QString() : QStringLiteral("color: %1").arg(colors::error(colors::dark_background(palette())).name()));
    const bool polled = s.running() && ((a.rig_poll_interval > 0 && a.rig_model != rig::MODEL_NONE) || a.tci);  // TCI reports the dial unasked
    dial_->setVisible(polled);
    if (polled) {
        const auto hz = s.rig_frequency();
        dial_->setText(hz ? tr("%1 MHz").arg(*hz / 1e6, 0, 'f', 4) : tr("Dial -"));
    }

    const auto bursts = s.take_bursts();
    const int cap = connected ? l.cap : arq::path_cap(a.tx_path);
    for (const auto& b : bursts)
        if (b.decoded) ladder_.update(cap, b.mode);
    ladder_.update(cap, l.mode);
    const std::string in_use = ladder_.mode();
    const auto* m = in_use.empty() ? nullptr : arq::mode(in_use);
    mode_->setText(in_use.empty() ? QStringLiteral("-") : m ? tr("%1, %2 Hz").arg(qs(in_use)).arg(arq::width_hz(*m), 0, 'f', 0) : qs(in_use));
    ladder_view_->set(ladder_);
    if (const auto& rungs = ladder_.rungs(); !rungs.empty()) {
        const auto kbps = [](double bps) { return QString::number(bps / 1000.0, 'f', 1); };
        const int at = ladder_.current();
        ladder_text_->setText(at < 0 ? tr("up to %1 kbps").arg(kbps(rungs.back().bps))
                                     : tr("%1 of %2 kbps").arg(kbps(rungs[static_cast<std::size_t>(at)].bps), kbps(rungs.back().bps)));
    }
    set_lamp(busy_, s.busy(), colors::busy());
    set_lamp(ptt_, s.ptt(), colors::tx());

    // throughput: bytes this connection, and their rate over the stats interval
    const auto now = std::chrono::steady_clock::now();
    if (!samples_.empty() && (l.rx_bytes < samples_.back().rx || l.tx_bytes < samples_.back().tx)) samples_.clear();  // a new connection
    samples_.push_back({now, l.rx_bytes, l.tx_bytes});
    const double window = a.stats_interval > 0 ? a.stats_interval : 60.0;
    while (samples_.size() > 2 && std::chrono::duration<double>(now - samples_[1].t).count() >= window) samples_.pop_front();
    const double dt = std::chrono::duration<double>(now - samples_.front().t).count();
    const auto bps = [&](std::int64_t d) { return dt > 0 ? 8.0 * static_cast<double>(d) / dt : 0.0; };
    const auto show = [](const Stat& st, const QString& value, const QString& unit, const QString& more) {
        st.value->setText(value);
        st.unit->setText(unit);
        st.more->setText(more);
        const QString name = QStringLiteral("%1: %2 %3, %4").arg(st.title, value, unit, more);
        if (st.value->accessibleName() != name) st.value->setAccessibleName(name);
    };
    const auto rx = rate_text(bps(l.rx_bytes - samples_.front().rx)), tx = rate_text(bps(l.tx_bytes - samples_.front().tx));
    show(rx_, rx.first, rx.second, bytes_text(l.rx_bytes));
    show(tx_, tx.first, tx.second, bytes_text(l.tx_bytes));
    for (const auto& b : bursts)
        if (b.snr_db && b.decoded) show(snr_, QString::number(*b.snr_db, 'f', 1), tr("dB"), b.from.empty() ? tr("last burst") : tr("from %1").arg(qs(b.from)));

    const app::AudioCounters c = s.counters();
    QStringList trouble;  // only what went wrong
    const std::pair<QString, double> counts[] = {{tr("overflows"), double(c.overflows)}, {tr("dropped"), double(c.dropped)}, {tr("late"), double(c.late)},
                                                 {tr("underruns"), double(c.underruns)}, {tr("decode dropped"), double(c.decode_dropped)}};
    for (const auto& [what, n] : counts)
        if (n > 0) trouble << QStringLiteral("%1 %2").arg(what).arg(n, 0, 'f', 0);
    counters_->setText(tr("Audio: %1, backlog %2 s").arg(trouble.isEmpty() ? tr("no errors") : trouble.join(QStringLiteral(", "))).arg(c.backlog_s, 0, 'f', 1));
    const QString alarm = trouble.isEmpty() ? QString() : QStringLiteral("color: %1").arg(colors::error(colors::dark_background(palette())).name());
    if (counters_->styleSheet() != alarm) counters_->setStyleSheet(alarm);

    // Screen readers hear what changed since the last poll, as the operator chose.
    const Said now_said{true, s.running(), s.busy(), s.ptt(), link};
    if (const QString n = news(said_, now_said, announce_level_, error_); !n.isEmpty()) announce(n);
    said_ = now_said;

    if (auto c = s.take_constellation()) constellation_->set(std::move(*c));
    append_bursts(bursts);
    if (files_page_ && pages_->currentIndex() == FILES) files_page_->refresh(error_);  // the minutes since a station was heard

    if (sounding_->isVisible()) sounding_->refresh();
    s.set_monitor(monitoring_->isChecked(), monitor_->follow->isChecked());  // a restarted station's too
    monitor_->add(s.take_dumps());
}

void MainWindow::append_bursts(const std::vector<app::BurstLogEntry>& bursts) {
    if (bursts.empty()) return;
    QScrollBar* bar = log_->verticalScrollBar();
    const int old_value = bar->value();
    const bool at_top = old_value == bar->minimum();
    int added_px = 0;
    for (const auto& b : bursts) {
        log_->insertRow(0);  // newest first
        const auto when = QDateTime::fromMSecsSinceEpoch(
            std::chrono::duration_cast<std::chrono::milliseconds>(b.when.time_since_epoch()).count());
        const QStringList cells = {when.toString(QStringLiteral("HH:mm:ss")), b.from.empty() ? QStringLiteral("-") : qs(b.from), tr("%1 x%2").arg(qs(b.mode)).arg(b.n_cw),
                                   b.snr_db ? QString::number(*b.snr_db, 'f', 1) : QStringLiteral("-"),
                                   b.lost             ? tr("Lost")
                                   : b.another        ? tr("Another session")  // named by the monitor
                                   : b.decoded == 0   ? tr("Undecoded")  // none of it ours, or none of it decoded
                                   : b.failed         ? tr("Incomplete data (%1/%2)").arg(b.n_cw - b.failed).arg(b.n_cw)
                                                      : tr("OK")};
        for (int i = 0; i < cells.size(); ++i) log_->setItem(0, i, new QTableWidgetItem(cells[i]));
        log_->item(0, 3)->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        log_->item(0, 4)->setData(MARK_ROLE, static_cast<int>(mark_of(b)));
        log_->item(0, 4)->setIcon(result_mark(mark_of(b), palette()));
        added_px += log_->rowHeight(0);
    }
    // Dropping the current row makes QItemSelectionModel move currentIndex to the
    // last surviving row, which triggers QAbstractItemView's autoScroll and snaps
    // the view to the oldest rows at the bottom (#294). Clear it before trimming.
    if (log_->currentRow() >= MAX_LOG_ROWS) log_->setCurrentIndex(QModelIndex());
    while (log_->rowCount() > MAX_LOG_ROWS) log_->removeRow(log_->rowCount() - 1);
    if (!at_top) {
        // Keep the rows the user scrolled to stationary in the viewport; doItemsLayout()
        // updates bar->maximum() synchronously when the table grew.
        log_->doItemsLayout();
        const int delta = log_->verticalScrollMode() == QAbstractItemView::ScrollPerPixel
                              ? added_px
                              : static_cast<int>(bursts.size());
        bar->setValue(std::min(old_value + delta, bar->maximum()));
    }
}

void MainWindow::open_sounding() {
    sounding_->refresh();
    sounding_->show();
    sounding_->raise();
    sounding_->activateWindow();
}

void MainWindow::open_monitor() {
    monitoring_->setChecked(true);
    show_page(MONITOR);
    poll();
}

void MainWindow::open_settings() {
    if (settings_) return show_page(SETTINGS);  // open already, with changes not saved yet
    QStringList inputs, outputs;
    try {
        const auto devices = app::audio_devices();
        inputs = names(devices.inputs);
        outputs = names(devices.outputs);
    } catch (const std::exception& e) {  // the sound server gone: the page still opens, the saved devices "(not found)"
        app::log_line(app::ERROR, e.what());
    }
    settings_ = new SettingsDialog(station_->args(), inputs, outputs, station_->running(), settings_page_);
    settings_->setObjectName(QStringLiteral("settings"));
    settings_->setWindowFlags(Qt::Widget);  // a page of this window
    settings_->set_station(station_.get());
    settings_->set_announce(announce_level_);
    settings_->set_language(app::language());
    settings_->set_files(files_page_ != nullptr);
    settings_->set_appearance(theme::appearance_from(store_.value(QStringLiteral("gui/appearance")).toString()));
    connect(settings_, &QDialog::finished, this, [this](int result) {
        SettingsDialog* d = settings_;
        if (result != QDialog::Accepted) {
            close_settings();
            return show_page(home());
        }
        set_announce(d->announce());
        set_appearance(d->appearance());
        app::Args a = station_->args();
        d->apply_to(a);
        const QString language = d->language();
        const bool files = d->files();
        close_settings();
        save_settings(store_, a);
        if (files != (files_page_ != nullptr)) {
            store_.setValue(QLatin1String(app::FILES_KEY), files);
            set_files(files);
            restart(a);  // the station has it, or no longer does
        } else {
            apply_settings(a);
        }
        if (language != app::language()) {
            store_.setValue(QLatin1String(app::LANGUAGE_KEY), language);
            if (reopen) return reopen(std::nullopt);
        }
        show_page(home());
    });
    settings_page_->layout()->addWidget(settings_);
    settings_->show();
    show_page(SETTINGS);
}

void MainWindow::apply_settings(const app::Args& a) {
    app::update_log(station_->args(), a);
    if (station_->update(a)) {  // live: sessions and clients kept
        poll();
        return;
    }
    restart(a);
}

}  // namespace data2g::gui
