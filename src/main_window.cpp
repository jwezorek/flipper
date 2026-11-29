#include "main_window.hpp"
#include "edit_mode.hpp"
#include "analysis_panel.hpp"
#include <QBoxLayout>
#include <QCheckBox>
#include <QKeyEvent>
#include <QLabel>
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
    play_controls_ = new QWidget(contents);
    auto* controls = new QHBoxLayout(play_controls_);
    stamp_labels_ = new QCheckBox(tr("Stamp labels (S)"), play_controls_);
    stamp_labels_->setObjectName("playStampLabels");
    coordinates_ = new QCheckBox(tr("Coordinates (C)"), play_controls_);
    coordinates_->setObjectName("playCoordinates");
    play_readout_ = new QLabel(play_controls_);
    play_readout_->setObjectName("playHoverCoordinates");
    play_readout_->hide();
    controls->addWidget(stamp_labels_);
    controls->addWidget(coordinates_);
    controls->addWidget(play_readout_);
    controls->addStretch();
    layout->addWidget(play_controls_);
    editor_ = new edit_mode(levels_, level_index_, path, contents);
    board_ = make_board();
    connect(stamp_labels_, &QCheckBox::toggled, this,
            [this](bool checked) { board_->set_stamp_labels_visible(checked); });
    connect(coordinates_, &QCheckBox::toggled, play_readout_, &QWidget::setVisible);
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
    connect(board, &game_board::coordinates_changed, this, [this, board](const QString& text) {
        if (board != board_) return;
        if (mode_ == board_mode::edit) editor_->analysis()->set_coordinates(text);
        else play_readout_->setText(text);
    });
    return board;
}

void jw::main_window::refresh_level() {
    editor_->refresh_controls();
    play_controls_->setEnabled(!levels_.empty());
    play_readout_->clear();
    board_->setVisible(!levels_.empty());
    if (!levels_.empty()) {
        board_->set(levels_[level_index_], level_index_ + 1 < levels_.size(), mode_,
                    stamp_labels_->isChecked());
    }
}

void jw::main_window::keyPressEvent(QKeyEvent* event) {
    const int key = event->key();
    if (mode_ == board_mode::play && !levels_.empty() && event->modifiers() == Qt::NoModifier &&
        (key == Qt::Key_S || key == Qt::Key_C)) {
        if (!event->isAutoRepeat()) {
            (key == Qt::Key_S ? stamp_labels_ : coordinates_)->toggle();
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
    play_controls_->setVisible(!editing);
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

