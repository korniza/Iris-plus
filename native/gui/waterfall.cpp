#include "waterfall.hpp"

#include <QKeyEvent>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "app/spectrum.hpp"
#include "colors.hpp"
#include "generated/config.hpp"
#include "theme.hpp"

namespace qrqdelta::gui {

namespace {

using namespace app::spectrum;
constexpr std::size_t METER_SAMPLES = config::FS / 10;  // one engine block

const QColor OK = colors::good(true), CAUTION = colors::busy(), DANGER = colors::tx();  // on black
constexpr double METER_FLOOR_DB = -60.0;  // the meter's bottom, as draw_level_meter
constexpr int METER_W = 52, GAP = 10, RADIUS = 10;  // pixels: the meter's strip, the space beside it, the corners
constexpr double DESCRIBED_STEP_DB = 3.0;  // the level in the description, rounded: it changes ten times a second

}  // namespace

Waterfall::Waterfall(QWidget* parent, int fps) : QWidget(parent) {
    setMinimumSize(160, 90);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName(tr("Waterfall"));
    describe();
    timer_ = new QTimer(this);
    connect(timer_, &QTimer::timeout, this, &Waterfall::tick);
    set_fps(fps);
}

void Waterfall::set_fps(int fps) { timer_->start(std::max(1, 1000 / std::max(1, fps))); }

int Waterfall::scope_width() const { return std::max(1, width() - METER_W - GAP); }

QRect Waterfall::clip_rect() const {
    const QFontMetrics fm(font());
    const QSize s(fm.horizontalAdvance(tr("CLIP")) + 22, fm.height() + 8);
    return {scope_width() - s.width() - 8, 8, s.width(), s.height()};
}

void Waterfall::ensure_image() {
    const qreal dpr = devicePixelRatioF();
    const int w = std::max(1, static_cast<int>(std::lround(scope_width() * dpr)));
    const int h = std::max(1, static_cast<int>(std::lround(height() * dpr)));
    if (image_.width() == w && image_.height() == h && qFuzzyCompare(image_.devicePixelRatio(), dpr)) return;
    // carry the history across a resize: rows kept, columns point-resampled
    QImage grown(w, h, QImage::Format_RGB888);
    grown.setDevicePixelRatio(dpr);
    grown.fill(theme::scope());
    if (!image_.isNull()) {
        const int rows = std::min(h, image_.height()), old_w = image_.width();
        for (int y = 0; y < rows; ++y) {
            const uchar* src = image_.constScanLine(y);
            uchar* dst = grown.scanLine(y);
            for (int x = 0; x < w; ++x) std::copy_n(src + std::min(old_w - 1, x * old_w / w) * 3, 3, dst + x * 3);
        }
    }
    image_ = std::move(grown);
}

void Waterfall::tick() {
    if (!source_) return;
    std::uint64_t total = 0;
    bool tx = false;
    const std::vector<double> block = source_(NFFT, &total, &tx);
    if (total == seen_ || block.size() < static_cast<std::size_t>(NFFT)) return;
    seen_ = total;

    if (!tx) {  // the meter is the input's: TX audio would read as clipping
        peak_ = app::spectrum::peak(block, METER_SAMPLES);
        clipping_ = peak_ >= CLIP;
        if (clipping_) clip_latched_ = true;
        describe();
    }

    ensure_image();
    const std::vector<Rgb> row = rgb_row(block, tx, image_.width());
    if (row.empty()) return;
    // one row = one pixel: scroll down by one, bottom-up in place
    const auto stride = static_cast<std::size_t>(image_.bytesPerLine());
    for (int y = image_.height() - 1; y > 0; --y) std::copy_n(image_.constScanLine(y - 1), stride, image_.scanLine(y));
    std::copy_n(row.front().data(), 3 * row.size(), image_.scanLine(0));
    update();
}

void Waterfall::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    ensure_image();
}

void Waterfall::paintEvent(QPaintEvent*) {
    ensure_image();
    QPainter painter(this);
    const QRectF scope(0, 0, scope_width(), height());
    QPainterPath corners;
    corners.addRoundedRect(scope, RADIUS, RADIUS);
    painter.save();
    painter.setClipPath(corners);
    painter.drawImage(QPointF(0, 0), image_);  // 1:1 by construction: a blit
    draw_grid(painter);
    painter.restore();
    draw_level_meter(painter);
    if (hasFocus()) {  // the focus ring: the highlight colour, 3:1 or more on the dark plot
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(palette().color(QPalette::Highlight), 2));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(scope.adjusted(1, 1, -1, -1), RADIUS - 1, RADIUS - 1);
    }
}

// A 500 Hz grid, labelled every kHz, shadowed for contrast.
void Waterfall::draw_grid(QPainter& painter) {
    const int w = scope_width(), h = height();
    const double scale = w / DISPLAY_HZ;
    for (int hz = 500; hz < static_cast<int>(DISPLAY_HZ); hz += 500) {
        const int x = static_cast<int>(hz * scale);
        const int len = hz % 1000 ? 4 : 8;
        painter.setPen(QColor(0, 0, 0, 150));
        painter.drawLine(x + 1, h - len, x + 1, h);
        painter.setPen(QColor(255, 255, 255, 190));
        painter.drawLine(x, h - len, x, h);
        if (hz % 1000) continue;
        const QString tick = QString::number(hz / 1000) + QStringLiteral("k");
        painter.setPen(QColor(0, 0, 0, 150));
        painter.drawText(x + 4, h - 3, tick);
        painter.setPen(QColor(255, 255, 255, 190));
        painter.drawText(x + 3, h - 4, tick);
    }
}

// The level in dBFS beside the spectrum: enough to set the sound card's gain.
void Waterfall::draw_level_meter(QPainter& painter) {
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    const QRectF strip(scope_width() + GAP, 0, METER_W, height());
    painter.setBrush(theme::scope());
    painter.drawRoundedRect(strip, RADIUS, RADIUS);
    const double db = 20.0 * std::log10(std::max(peak_, 1e-6));
    const double frac = std::clamp((db - METER_FLOOR_DB) / -METER_FLOOR_DB, 0.0, 1.0);

    QFont small = font();
    small.setPointSizeF(small.pointSizeF() * 0.85);
    painter.setFont(small);
    const double line = QFontMetricsF(small).height();
    painter.setPen(theme::colors(true).text);
    const QString level = peak_ > 0 ? QLocale::c().toString(std::max(METER_FLOOR_DB, std::round(db)) + 0.0, 'f', 0).replace(QLatin1Char('-'), QChar(0x2212)) : QStringLiteral("-");
    painter.drawText(QRectF(strip.left(), 7, METER_W, line), Qt::AlignCenter, level);
    painter.drawText(QRectF(strip.left(), 7 + line, METER_W, line), Qt::AlignCenter, tr("dBFS"));

    painter.setPen(Qt::NoPen);
    constexpr double BAR_W = 10;
    const double top = 15 + 2 * line;
    const QRectF track(strip.center().x() - BAR_W / 2, top, BAR_W, std::max(0.0, height() - top - 10));
    painter.setBrush(theme::colors(true).raised);
    painter.drawRoundedRect(track, BAR_W / 2, BAR_W / 2);
    if (frac > 0) {
        QRectF fill = track;
        fill.setTop(track.bottom() - track.height() * frac);
        QPainterPath inside;
        inside.addRoundedRect(track, BAR_W / 2, BAR_W / 2);
        painter.save();
        painter.setClipPath(inside);
        painter.fillRect(fill, clipping_ ? DANGER : frac > 0.85 ? CAUTION : OK);
        painter.restore();
    }
    if (clip_latched_) {
        QFont bold = font();
        bold.setBold(true);
        painter.setFont(bold);
        painter.setBrush(DANGER);
        painter.drawRoundedRect(clip_rect(), 6, 6);
        painter.setPen(Qt::black);
        painter.drawText(clip_rect(), Qt::AlignCenter, tr("CLIP"));
    }
}

void Waterfall::clear_clip() {
    clip_latched_ = false;
    describe();
    update();
}

void Waterfall::describe() {
    QString d = tr("The receive spectrum, 0 to %1 kHz, newest at the top.").arg(DISPLAY_HZ / 1000.0);
    if (peak_ > 0) {
        const double db = std::max(METER_FLOOR_DB, 20.0 * std::log10(peak_));
        d += QLatin1Char(' ') + tr("Receive level %1 dBFS.").arg(DESCRIBED_STEP_DB * std::round(db / DESCRIBED_STEP_DB) + 0.0, 0, 'f', 0);  // + 0.0: never "-0"
    } else {
        d += QLatin1Char(' ') + tr("No receive audio.");
    }
    if (clip_latched_) d += QLatin1Char(' ') + tr("CLIP: the receive audio reached full scale.");
    if (d != accessibleDescription()) setAccessibleDescription(d);
}

void Waterfall::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Menu || (event->key() == Qt::Key_F10 && event->modifiers() == Qt::ShiftModifier)) {
        Q_EMIT customContextMenuRequested(rect().center());
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void Waterfall::focusInEvent(QFocusEvent* event) {
    QWidget::focusInEvent(event);
    update();
}

void Waterfall::focusOutEvent(QFocusEvent* event) {
    QWidget::focusOutEvent(event);
    update();
}

void Waterfall::mousePressEvent(QMouseEvent* event) {
    if (clip_latched_ && (event->position().x() >= scope_width() || clip_rect().contains(event->position().toPoint()))) {
        clear_clip();
        return;
    }
    QWidget::mousePressEvent(event);
}

}  // namespace qrqdelta::gui
