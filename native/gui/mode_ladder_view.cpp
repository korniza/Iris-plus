#include "mode_ladder_view.hpp"

#include <QPainter>

#include <algorithm>
#include <cstddef>

#include "theme.hpp"

namespace qrqdelta::gui {

ModeLadderView::ModeLadderView(QWidget* parent) : QWidget(parent) {
    setMinimumSize(160, 40);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setAccessibleName(tr("Mode ladder"));
}

void ModeLadderView::set(const app::ModeLadder& l) {
    const int at = l.current();
    if (at == at_ && l.rungs().size() == rungs_.size() && (rungs_.empty() || l.rungs().back().name == rungs_.back().name)) return;
    rungs_ = l.rungs();
    at_ = at;
    const auto kbps = [](double bps) { return QString::number(bps / 1000.0, 'f', 1); };
    const int n = static_cast<int>(rungs_.size());
    setAccessibleDescription(n == 0     ? QString()
                             : at_ < 0 ? tr("%1 modes, the fastest %2 kbps. None in use yet.").arg(n).arg(kbps(rungs_.back().bps))
                                       : tr("Mode %1 of %2, slowest first: %3 kbps of %4.").arg(at_ + 1).arg(n).arg(
                                             kbps(rungs_[static_cast<std::size_t>(at_)].bps), kbps(rungs_.back().bps)));
    update();
}

void ModeLadderView::paintEvent(QPaintEvent*) {
    if (rungs_.empty()) return;
    const theme::Colors& c = theme::colors(palette());
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const double n = static_cast<double>(rungs_.size()), gap = std::clamp(width() * 0.004, 1.0, 4.0);
    const double w = (width() - gap * (n - 1)) / n, top = rungs_.back().bps;
    for (std::size_t i = 0; i < rungs_.size(); ++i) {
        const double h = height() * (0.1 + 0.9 * rungs_[i].bps / top);
        const QRectF bar(static_cast<double>(i) * (w + gap), height() - h, w, h);
        const int k = static_cast<int>(i);
        if (k == at_) {
            p.setPen(QPen(c.now_edge, 1.5));
            p.setBrush(c.now);
            p.drawRoundedRect(bar.adjusted(0.75, 0.75, -0.75, -0.75), 2, 2);
            continue;
        }
        p.setPen(Qt::NoPen);
        p.setBrush(k < at_ ? c.primary : c.rung_edge);
        p.drawRoundedRect(bar, 2, 2);
        if (k < at_) continue;
        p.setBrush(c.rung);  // above: the edge shows as its top, 3:1 on the background
        p.drawRoundedRect(bar.adjusted(0, 1.5, 0, 0), 2, 2);
    }
}

}  // namespace qrqdelta::gui
