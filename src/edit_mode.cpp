#include "edit_mode.hpp"
#include "analysis_panel.hpp"
#include "pattern_gallery.hpp"
#include "game_board.hpp"
#include "hex_paint.hpp"

#include <QBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <algorithm>
#include <exception>
#include <limits>

bool jw::edit_cell_at(flipper_level& level, point position, const hex_grid_viewport& board,
                      const hex_grid_viewport& target, const std::vector<hex_grid_viewport>& stamps) {
    auto cycle_cell = [](hex_grid& grid, hex_coords cell, hex_grid* other_board) {
        const auto current = tile_at(grid, cell);
        tile next;
        switch (current) {
        case tile::empty:   next = tile::color_1; break;
        case tile::color_1: next = tile::color_2; break;
        case tile::color_2: next = tile::color_3; break;
        case tile::color_3: next = tile::hole; break;
        case tile::hole:    next = other_board ? tile::wall : tile::empty; break;
        case tile::wall:    next = tile::empty; break;
        default: return;
        }
        if (next == tile::empty) {
            grid.erase(cell);
            if (other_board) other_board->erase(cell);
        } else {
            grid[cell] = next;
            if (other_board && is_terrain(next)) (*other_board)[cell] = next;
        }
    };

    if (const auto cell = pick_board_cell(position, level.initial_configuration, board)) {
        cycle_cell(level.initial_configuration, *cell, &level.target);
        return true;
    }
    if (const auto cell = pick_board_cell(position, level.target, target)) {
        cycle_cell(level.target, *cell, &level.initial_configuration);
        return true;
    }
    static const auto stamp_cells = hex_grid_cells(k_stamp_grid_radius);
    for (std::size_t i = 0; i < stamps.size(); ++i) {
        const auto cell = screen_loc_to_hex(position, stamps[i]);
        if (stamp_cells.contains(cell)) {
            cycle_cell(level.stamps.at(i), cell, nullptr);
            return true;
        }
    }
    return false;
}

jw::edit_mode::edit_mode(std::vector<flipper_level>& levels, std::size_t& level_index,
                         const QString& path, QWidget* parent)
    : QWidget(parent), levels_(levels), level_index_(level_index) {
    auto* rows = new QVBoxLayout(this);
    auto* files = new QHBoxLayout;
    auto* controls = new QHBoxLayout;
    rows->addLayout(files);
    rows->addLayout(controls);

    auto button = [this](QHBoxLayout* row, const QString& title, const char* name) {
        auto* widget = new QPushButton(title, this);
        widget->setObjectName(name);
        row->addWidget(widget);
        return widget;
    };
    auto* path_edit = new QLineEdit(path, this);
    path_edit->setObjectName("levelPath");
    auto* path_label = new QLabel(tr("JSON file"), this);
    path_label->setBuddy(path_edit);
    files->addWidget(path_label);
    files->addWidget(path_edit, 1);
    auto* save = button(files, tr("Save"), "saveLevels");
    auto* load = button(files, tr("Load"), "loadLevels");
    auto* status = new QLabel(this);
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
                emit level_changed();
            } else {
                to_json(levels_, file);
            }
            status->setText(loading ? tr("Levels loaded.") : tr("Levels saved."));
        } catch (const std::exception& error) {
            status->setText(QString::fromUtf8(error.what()));
        }
        status->show();
        parentWidget()->layout()->activate();
        window()->adjustSize();
    };
    connect(load, &QPushButton::clicked, this, [file_action] { file_action(true); });
    connect(save, &QPushButton::clicked, this, [file_action] { file_action(false); });

    auto* level_label = new QLabel(tr("Level"), this);
    level_number_ = new QSpinBox(this);
    level_number_->setObjectName("levelNumber");
    level_number_->setKeyboardTracking(false);
    level_number_->installEventFilter(this);
    level_label->setBuddy(level_number_);
    controls->addWidget(level_label);
    controls->addWidget(level_number_);
    auto* add = button(controls, tr("Add level"), "addLevel");
    delete_level_ = button(controls, tr("Delete level"), "deleteLevel");
    auto* moves_label = new QLabel(tr("Max moves"), this);
    max_moves_ = new QSpinBox(this);
    max_moves_->setObjectName("maxMoves");
    max_moves_->setRange(-1, std::numeric_limits<int>::max());
    max_moves_->setSpecialValueText(tr("Unlimited"));
    max_moves_->setKeyboardTracking(false);
    max_moves_->installEventFilter(this);
    moves_label->setBuddy(max_moves_);
    controls->addWidget(moves_label);
    controls->addWidget(max_moves_);
    add_stamp_ = button(controls, tr("Add stamp"), "addStamp");
    remove_stamp_ = button(controls, tr("Remove last stamp"), "removeStamp");
    controls->addStretch();
    controls->addWidget(new QLabel(tr("Click to cycle colors, holes and board walls."), this));
    play_ = button(controls, tr("Play level (E)"), "playLevel");
    connect(level_number_, &QSpinBox::valueChanged, this, [this](int number) {
        level_index_ = number - 1;
        emit level_changed();
    });
    connect(max_moves_, &QSpinBox::valueChanged, this, [this](int value) {
        levels_.at(level_index_).max_moves = value < 0 ? std::nullopt : std::optional{value};
        emit level_changed();
    });
    connect(add, &QPushButton::clicked, this, [this] {
        const auto index = levels_.empty() ? 0 : level_index_ + 1;
        levels_.insert(levels_.begin() + index, flipper_level{{}, {}, {hex_grid{}}});
        level_index_ = index;
        emit level_changed();
    });
    connect(delete_level_, &QPushButton::clicked, this, [this] {
        levels_.erase(levels_.begin() + level_index_);
        level_index_ = levels_.empty() ? 0 : std::min(level_index_, levels_.size() - 1);
        emit level_changed();
    });
    connect(add_stamp_, &QPushButton::clicked, this, [this] {
        levels_.at(level_index_).stamps.emplace_back();
        emit level_changed();
    });
    connect(remove_stamp_, &QPushButton::clicked, this, [this] {
        levels_.at(level_index_).stamps.pop_back();
        emit level_changed();
    });
    connect(play_, &QPushButton::clicked, this, &edit_mode::toggle_requested);
    analysis_ = new analysis_panel(this);
    rows->addWidget(analysis_);
    connect(analysis_, &analysis_panel::analyze_requested, this, [this] {
        analysis_->start(levels_.at(level_index_));
    });
    connect(analysis_, &analysis_panel::patterns_requested, this, [this] {
        auto* browser = new pattern_gallery(this);
        browser->setAttribute(Qt::WA_DeleteOnClose);
        connect(browser, &QDialog::accepted, this, [this, browser] {
            levels_.at(level_index_).target = browser->selected_target();
            emit level_changed();
        });
        browser->start(levels_.at(level_index_));
    });
}

void jw::edit_mode::refresh_controls() {
    const int count = static_cast<int>(levels_.size());
    const QSignalBlocker block(level_number_);
    level_number_->setRange(count ? 1 : 0, count);
    level_number_->setValue(count ? static_cast<int>(level_index_ + 1) : 0);
    level_number_->setSuffix(tr(" of %1").arg(count));
    level_number_->setEnabled(count > 0);
    const QSignalBlocker block_moves(max_moves_);
    max_moves_->setEnabled(count > 0);
    max_moves_->setValue(count ? levels_[level_index_].max_moves.value_or(-1) : -1);
    delete_level_->setEnabled(count > 0);
    add_stamp_->setEnabled(count > 0);
    remove_stamp_->setEnabled(count && !levels_[level_index_].stamps.empty());
    play_->setEnabled(count > 0);
    analysis_->clear(count > 0);
    analysis_->set_coordinates({});
}

bool jw::edit_mode::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::KeyPress) {
        const auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() == Qt::Key_E && key->modifiers() == Qt::NoModifier) {
            if (!key->isAutoRepeat()) {
                if (watched == max_moves_) max_moves_->interpretText();
                emit toggle_requested();
            }
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}
