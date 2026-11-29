#include "main_window.hpp"
#include <QBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVariantAnimation>
#include <algorithm>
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
    board_ = make_board();
    editor_ = make_editor(path);
    layout->addWidget(editor_);
    editor_->hide();
    refresh_level();
    installEventFilter(this);
}

jw::game_board* jw::main_window::make_board() {
    auto* board = new game_board(viewport_);
    board->setFixedSize(viewport_->size());
    connect(board, &game_board::advance_requested, this, [this, board] { advance_level(board); });
    connect(board, &game_board::level_edited, this, [this](const flipper_level& level) {
        levels_.at(level_index_) = level;
    });
    return board;
}

QWidget* jw::main_window::make_editor(const QString& path) {
    auto* panel = new QWidget(centralWidget());
    auto* rows = new QVBoxLayout(panel);
    auto* files = new QHBoxLayout;
    auto* controls = new QHBoxLayout;
    rows->addLayout(files);
    rows->addLayout(controls);

    auto button = [panel](QHBoxLayout* row, const QString& title, const char* name) {
        auto* widget = new QPushButton(title, panel);
        widget->setObjectName(name);
        row->addWidget(widget);
        return widget;
    };
    auto* path_edit = new QLineEdit(path, panel);
    path_edit->setObjectName("levelPath");
    auto* path_label = new QLabel(tr("JSON file"), panel);
    path_label->setBuddy(path_edit);
    files->addWidget(path_label);
    files->addWidget(path_edit, 1);
    auto* save = button(files, tr("Save"), "saveLevels");
    auto* load = button(files, tr("Load"), "loadLevels");
    auto* status = new QLabel(panel);
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    rows->addWidget(status);
    status->hide();
    auto file_action = [this, path_edit, status](bool loading) {
        const auto file = path_edit->text().toStdString();
        try {
            if (loading) {
                levels_ = from_json(file);
                level_index_ = 0;
                refresh_level();
            } else {
                to_json(levels_, file);
            }
            status->setText(loading ? tr("Levels loaded.") : tr("Levels saved."));
        } catch (const std::exception& error) {
            status->setText(QString::fromUtf8(error.what()));
        }
        status->show();
        centralWidget()->layout()->activate();
        adjustSize();
    };
    connect(load, &QPushButton::clicked, this, [file_action] { file_action(true); });
    connect(save, &QPushButton::clicked, this, [file_action] { file_action(false); });

    auto* level_label = new QLabel(tr("Level"), panel);
    level_number_ = new QSpinBox(panel);
    level_number_->setObjectName("levelNumber");
    level_number_->setKeyboardTracking(false);
    level_number_->installEventFilter(this);
    level_label->setBuddy(level_number_);
    controls->addWidget(level_label);
    controls->addWidget(level_number_);
    auto* add = button(controls, tr("Add level"), "addLevel");
    delete_level_ = button(controls, tr("Delete level"), "deleteLevel");
    add_stamp_ = button(controls, tr("Add stamp"), "addStamp");
    remove_stamp_ = button(controls, tr("Remove last stamp"), "removeStamp");
    controls->addStretch();
    controls->addWidget(new QLabel(tr("Click a hex to cycle its color."), panel));
    play_ = button(controls, tr("Play level (E)"), "playLevel");
    connect(level_number_, &QSpinBox::valueChanged, this, [this](int number) {
        level_index_ = number - 1;
        refresh_level();
    });
    connect(add, &QPushButton::clicked, this, [this] {
        const auto index = levels_.empty() ? 0 : level_index_ + 1;
        levels_.insert(levels_.begin() + index, flipper_level{{}, {}, {hex_grid{}}});
        level_index_ = index;
        refresh_level();
    });
    connect(delete_level_, &QPushButton::clicked, this, [this] {
        levels_.erase(levels_.begin() + level_index_);
        level_index_ = levels_.empty() ? 0 : std::min(level_index_, levels_.size() - 1);
        refresh_level();
    });
    connect(add_stamp_, &QPushButton::clicked, this, [this] {
        levels_.at(level_index_).stamps.emplace_back();
        refresh_level();
    });
    connect(remove_stamp_, &QPushButton::clicked, this, [this] {
        levels_.at(level_index_).stamps.pop_back();
        refresh_level();
    });
    connect(play_, &QPushButton::clicked, this, &main_window::toggle_editor);
    return panel;
}

void jw::main_window::refresh_level() {
    const int count = static_cast<int>(levels_.size());
    const QSignalBlocker block(level_number_);
    level_number_->setRange(count ? 1 : 0, count);
    level_number_->setValue(count ? static_cast<int>(level_index_ + 1) : 0);
    level_number_->setSuffix(tr(" of %1").arg(count));
    level_number_->setEnabled(count > 0);
    delete_level_->setEnabled(count > 0);
    add_stamp_->setEnabled(count > 0);
    remove_stamp_->setEnabled(count && !levels_[level_index_].stamps.empty());
    play_->setEnabled(count > 0);
    board_->setVisible(count > 0);
    if (count) {
        board_->set(levels_[level_index_], level_index_ + 1 < levels_.size(), mode_);
    }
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

bool jw::main_window::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::KeyPress) {
        const auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() == Qt::Key_E && key->modifiers() == Qt::NoModifier) {
            if (!key->isAutoRepeat()) {
                toggle_editor();
            }
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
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

