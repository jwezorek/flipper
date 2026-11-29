#pragma once

#include <QWidget>
#include <optional>
#include <variant>
#include "flipper.hpp"

class QLabel;

/*------------------------------------------------------------------------------------------------*/

namespace jw {

    using hover_state = std::variant<hex_coords, int>;

    class game_board : public QWidget {

        Q_OBJECT

        std::optional<level_state> state_;
        std::optional<hover_state> hover_item_;
        std::vector<hex_grid_viewport> stamps_viewports_;
        QLabel* solved_message_;
        bool has_next_level_ = false;

    protected:
        void mouseMoveEvent(QMouseEvent* event) override;
        void leaveEvent(QEvent* event) override;
        void mousePressEvent(QMouseEvent* event) override;

    public:
        explicit game_board(QWidget* parent = nullptr);
        void paintEvent(QPaintEvent*) override;
        void set(const flipper_level& lvl, bool has_next_level = false);

    signals:
        void solved();
        void advance_requested();
    };


}
