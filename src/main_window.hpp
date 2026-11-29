#pragma once

#include <QMainWindow>
#include "game_board.hpp"

/*------------------------------------------------------------------------------------------------*/

namespace jw {

    constexpr int k_board_wd = 1280;
    constexpr int k_board_hgt = 720;

    class main_window : public QMainWindow {
        Q_OBJECT

    public:
        explicit main_window(std::vector<flipper_level> levels, QWidget* parent = nullptr);

    private:
        game_board* make_board();
        void advance_level(game_board* outgoing);

        std::vector<flipper_level> levels_;
        std::size_t level_index_ = 0;
    };

}
