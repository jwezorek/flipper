#include "main_window.hpp"
#include "edit_mode.hpp"
#include "analysis_panel.hpp"
#include <QBoxLayout>
#include <QKeyEvent>
#include <QVariantAnimation>
#include <utility>

/*------------------------------------------------------------------------------------------------*/

jw::main_window::main_window(std::vector<flipper_level> levels, QWidget* parent, const QString& path)
    : QMainWindow(parent), levels_(std::move(levels)) {
    setWindowTitle(tr("flipper"));
    auto* contents = new QWidget(this);
    setCentralWidget(contents);
    auto* layout = new QVBoxLayout(contents);
    layout->setSizeConstraint(QLayout::SetFixedSize);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    viewport_ = new QWidget(contents);
    viewport_->setFixedSize(k_board_wd, k_board_hgt);
    layout->addWidget(viewport_);
    editor_ = new edit_mode(levels_, level_index_, path, contents);
    board_ = make_board();
    connect(editor_, &edit_mode::level_changed, this, &main_window::refresh_level);
    connect(editor_, &edit_mode::toggle_requested, this, &main_window::toggle_editor);
    layout->addWidget(editor_);
    editor_->hide();
    refresh_level();
    installEventFilter(editor_);
}

jw::game_board* jw::main_window::make_board() {
    auto* board = new game_board(viewport_);
    board->setFixedSize(viewport_->size());
    connect(board, &game_board::advance_requested, this, [this, board] { advance_level(board); });
    connect(board, &game_board::level_edited, this, [this](const flipper_level& level) {
        levels_.at(level_index_) = level;
        editor_->analysis()->clear(true);
    });
    connect(board, &game_board::coordinates_changed, editor_->analysis(), &analysis_panel::set_coordinates);
    return board;
}

void jw::main_window::refresh_level() {
    editor_->refresh_controls();
    board_->setVisible(!levels_.empty());
    if (!levels_.empty()) {
        board_->set(levels_[level_index_], level_index_ + 1 < levels_.size(), mode_,
                    display_labels_);
    }
}

void jw::main_window::keyPressEvent(QKeyEvent* event) {
    if (mode_ == board_mode::play && board_->isEnabled() && !levels_.empty() &&
        event->matches(QKeySequence::Undo)) {
        board_->undo_move();
        event->accept();
        return;
    }
    if (mode_ == board_mode::play && !levels_.empty() && event->modifiers() == Qt::NoModifier &&
        event->key() == Qt::Key_D) {
        if (!event->isAutoRepeat()) {
            display_labels_ = !display_labels_;
            board_->set_display_labels(display_labels_);
        }
        event->accept();
        return;
    }
    QMainWindow::keyPressEvent(event);
}

void jw::main_window::toggle_editor() {
    const bool editing = mode_ != board_mode::edit;
    mode_ = editing ? board_mode::edit : board_mode::play;
    editor_->setVisible(editing);
    refresh_level();
    centralWidget()->layout()->activate();
    adjustSize();
    board_->setFocus();
}

void jw::main_window::advance_level(game_board* outgoing) {
    outgoing->setEnabled(false);
    if (level_index_ + 1 == levels_.size()) {
        return;
    }

    ++level_index_;
    auto* incoming = make_board();
    board_ = incoming;
    refresh_level();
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

