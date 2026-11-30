#pragma once

#include <QWidget>
#include <optional>
#include <variant>
#include "placement.hpp"

class QLabel;

/*------------------------------------------------------------------------------------------------*/

namespace jw {

    using hover_state = std::variant<hex_coords, int>;
    enum class board_mode { play, edit };

    class game_board : public QWidget {

        Q_OBJECT

        std::optional<level_state> state_;
        std::optional<hover_state> hover_item_;
        std::vector<hex_grid_viewport> stamps_viewports_;
        std::vector<QLabel*> stamp_labels_;
        QLabel* solved_message_;
        QLabel* move_counter_;
        bool has_next_level_ = false;
        bool show_board_coordinates_ = false;
        board_mode mode_ = board_mode::play;
        bool move_limit_reached() const;
        void refresh_move_counter();

    protected:
        void mouseMoveEvent(QMouseEvent* event) override;
        void leaveEvent(QEvent* event) override;
        void mousePressEvent(QMouseEvent* event) override;

    public:
        explicit game_board(QWidget* parent = nullptr);
        void paintEvent(QPaintEvent*) override;
        void set(const flipper_level& lvl, bool has_next_level = false, board_mode mode = board_mode::play,
                 bool display_labels = false);
        void set_display_labels(bool enabled);
        void undo_move();

    signals:
        void solved();
        void advance_requested();
        void level_edited(const flipper_level& level);
        void coordinates_changed(const QString& text);
    };


}
