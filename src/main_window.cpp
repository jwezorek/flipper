#include "main_window.hpp"
#include <QVariantAnimation>
#include <utility>

/*------------------------------------------------------------------------------------------------*/

jw::main_window::main_window(std::vector<flipper_level> levels, QWidget* parent)
    : QMainWindow(parent), levels_(std::move(levels)) {
    setWindowTitle(tr("flipper"));
    auto* viewport = new QWidget(this);
    viewport->setFixedSize(k_board_wd, k_board_hgt);
    setCentralWidget(viewport);
    if (!levels_.empty()) {
        make_board();
    }
}

jw::game_board* jw::main_window::make_board() {
    auto* board = new game_board(centralWidget());
    board->setFixedSize(centralWidget()->size());
    board->set(levels_.at(level_index_), level_index_ + 1 < levels_.size());
    connect(board, &game_board::advance_requested, this, [this, board] { advance_level(board); });
    return board;
}

void jw::main_window::advance_level(game_board* outgoing) {
    outgoing->setEnabled(false);
    if (level_index_ + 1 == levels_.size()) {
        return;
    }

    ++level_index_;
    auto* incoming = make_board();
    const int width = outgoing->width();
    incoming->move(width, 0);
    incoming->setEnabled(false);
    incoming->show();

    auto* slide = new QVariantAnimation(this);
    slide->setStartValue(0);
    slide->setEndValue(width);
    slide->setDuration(450);
    slide->setEasingCurve(QEasingCurve::InOutCubic);
    connect(slide, &QVariantAnimation::valueChanged, this,
        [outgoing, incoming, width](const QVariant& value) {
            const int offset = value.toInt();
            outgoing->move(-offset, 0);
            incoming->move(width - offset, 0);
        });
    connect(slide, &QVariantAnimation::finished, this, [outgoing, incoming] {
        outgoing->deleteLater();
        incoming->setEnabled(true);
    });
    slide->start(QAbstractAnimation::DeleteWhenStopped);
}

