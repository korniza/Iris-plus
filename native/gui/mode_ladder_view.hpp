// The mode ladder (app/mode_ladder.hpp) drawn: a bar for each mode the station
// may use, slowest first, as tall as it is fast; those below the one in use are
// filled, and that one is in amber with an outline. Its accessible description
// says it in words, as the web page's does.
#pragma once

#include <QWidget>

#include "app/mode_ladder.hpp"

namespace qrqdelta::gui {

class ModeLadderView : public QWidget {
    Q_OBJECT

public:
    explicit ModeLadderView(QWidget* parent = nullptr);
    void set(const app::ModeLadder& l);
    QSize sizeHint() const override { return {320, 62}; }

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    std::vector<app::ModeLadder::Rung> rungs_;
    int at_ = -1;
};

}  // namespace qrqdelta::gui
