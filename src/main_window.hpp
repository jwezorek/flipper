#pragma once

#include <QMainWindow>
#include "game_board.hpp"

class QCheckBox;

/*------------------------------------------------------------------------------------------------*/

namespace jw {

    class edit_mode;

    constexpr int k_board_wd = 1280;
    constexpr int k_board_hgt = 720;

    class main_window : public QMainWindow {
        Q_OBJECT

    public:
        explicit main_window(std::vector<flipper_level> levels, QWidget* parent = nullptr,
                             const QString& path = {});

    protected:
        void keyPressEvent(QKeyEvent* event) override;

    private:
        game_board* make_board();
        void advance_level(game_board* outgoing);
        void toggle_editor();
        void refresh_level();

        std::vector<flipper_level> levels_;
        std::size_t level_index_ = 0;
        board_mode mode_ = board_mode::play;
        QWidget* play_controls_;
        QCheckBox* stamp_labels_;
        QCheckBox* coordinates_;
        QLabel* play_readout_;
        QWidget* viewport_;
        game_board* board_;
        edit_mode* editor_;
    };

}
