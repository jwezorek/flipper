#pragma once

#include <QMainWindow>
#include "game_board.hpp"

class QPushButton;
class QSpinBox;

/*------------------------------------------------------------------------------------------------*/

namespace jw {

    constexpr int k_board_wd = 1280;
    constexpr int k_board_hgt = 720;

    class main_window : public QMainWindow {
        Q_OBJECT

    public:
        explicit main_window(std::vector<flipper_level> levels, QWidget* parent = nullptr,
                             const QString& path = {});

    protected:
        bool eventFilter(QObject* watched, QEvent* event) override;

    private:
        game_board* make_board();
        void advance_level(game_board* outgoing);
        QWidget* make_editor(const QString& path);
        void toggle_editor();
        void refresh_level();

        std::vector<flipper_level> levels_;
        std::size_t level_index_ = 0;
        board_mode mode_ = board_mode::play;
        QWidget* viewport_;
        game_board* board_;
        QWidget* editor_;
        QSpinBox* level_number_;
        QPushButton* delete_level_;
        QPushButton* add_stamp_;
        QPushButton* remove_stamp_;
        QPushButton* play_;
    };

}
