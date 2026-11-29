#include "game_board.hpp"
#include "main_window.hpp"
#include "hex_grid.hpp"
#include <QLabel>
#include <QMouseEvent>
#include <qpainter.h>
#include <ranges>
#include <array>
#include <algorithm>

namespace r = std::ranges;
namespace rv = std::ranges::views;

/*------------------------------------------------------------------------------------------------*/

namespace {

    template<class... Fs>
    struct overloaded : Fs... {
        using Fs::operator()...;
    };
    
    constexpr int k_empty_cell = -1;
    constexpr int k_stamp_grid_radius = 1;
    constexpr float k_grid_outline_width = 1.0f;
    constexpr float k_selected_stamp_outline_width = 3.0f;
    constexpr float k_hovered_stamp_outline_width = 1.0f;
    constexpr QColor k_stamp_shadow_color(0, 0, 0, 128);
    constexpr int k_board_sz = 4;
    constexpr float k_cell_sz = 45.0f;
    constexpr float k_stamp_cell_radius = 30.0f;
    constexpr float k_stamp_highlight_scale = 2 * k_stamp_grid_radius + 1 + 1.0f / 3.0f;
    constexpr int k_stamp_columns = 2;
    constexpr float k_left_marg_x = 110.0f;
    constexpr float k_middle_marg_x = 0.0f;
    constexpr float k_marg_y = 30.0f;
    constexpr bool k_pointy_hexes = false;

    const auto k_palette = std::array<QColor, jw::k_max_color_index + 1>{
        QColor::fromString("#ef476f"),
        QColor::fromString("#ffd166"),
        QColor::fromString("#06d6a0")
    };
    const auto k_bkgd_color = QColor::fromString("#118ab2");

    jw::hex_grid_viewport k_params{
        jw::point{ k_left_marg_x + static_cast<float>(jw::k_board_hgt) / 2.0f,
            static_cast<float>(jw::k_board_hgt) / 2.0f
        },
        k_cell_sz,
        k_pointy_hexes
    };

    jw::hex_grid_viewport k_target_hud_params{
        jw::point{ 100.0, 90.0 },
        10.0,
        k_pointy_hexes
    };

    jw::point from_qt_point(const QPoint& p) {
        return {
            static_cast<float>(p.x()),
            static_cast<float>(p.y())
        };
    }

    QPointF to_qt_point(const jw::point& pt) {
        return {
            pt.x, pt.y
        };
    }

    float distance(const jw::point& a, const jw::point& b) {
        auto diff = a - b;
        return std::sqrt(diff.x * diff.x + diff.y * diff.y);
    }

    bool is_on_hex_board(const jw::hex_coords& hex) {
        static auto board_cells = jw::hex_grid_cells(k_board_sz);
        return board_cells.contains(hex);
    }

    QPolygonF cell_polygon(const jw::hex_coords& hex,
            const jw::hex_grid_viewport& params, double scale = 1.0) {
        return jw::hexagon_vertices(hex, params, scale) | rv::transform(
            [](const auto& pt)->QPointF {
                return { pt.x, pt.y };
            }
        ) | r::to<QPolygonF>();
    }

    QRectF pad(QPointF p, float amount) {
        return QRectF(p.x() - amount, p.y() - amount, 2.0f * amount, 2.0f * amount);
    }

    void paint_tiles(QPainter& p, const jw::hex_grid& tiles,
            const jw::hex_grid_viewport& params) {

        static std::vector<QBrush> palette;
        if (palette.empty()) {
            palette = k_palette | rv::transform(
                [](const auto& color)->QBrush {
                    return QBrush(color);
                }
            ) | r::to<std::vector>();
        }

        for (const auto& [loc, color] : tiles) {
            if (color < 0 || color >= palette.size()) {
                continue;
            }
            p.setBrush(palette[color]);
            p.drawPolygon(cell_polygon(loc, params));
        }
    }

    void paint_hex_grid(QPainter& p, const jw::hex_grid& tiles, int sz, 
            const jw::hex_grid_viewport& params) {

        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(Qt::white);
        p.setPen(QPen(Qt::black, k_grid_outline_width));

        auto cells = jw::hex_grid_cells(sz);
        for (const auto& hex : cells) {
            p.drawPolygon(cell_polygon(hex, params));
        }

        paint_tiles(p, tiles, params);
    }

    jw::hex_grid_viewport make_nth_stamp_viewport(int i, float left, float top, 
            float col_width, float row_height, float offset_x, float offset_y) {

        auto col = i % k_stamp_columns;
        auto row = i / k_stamp_columns;
        auto x = left + (col * col_width) + offset_x;
        auto y = top + (row * row_height) + offset_y;

        return jw::hex_grid_viewport{
            jw::point{ x, y },
            std::min(k_stamp_cell_radius, row_height / (2 * k_stamp_highlight_scale)),
            k_pointy_hexes
        };

    }

    std::vector<jw::hex_grid_viewport> make_stamp_viewports(int n) {
        if (n == 0) {
            return {};
        }
        int rows = n / k_stamp_columns + (n % k_stamp_columns != 0);
        auto left = jw::k_board_hgt + k_left_marg_x + k_middle_marg_x;
        auto top = k_marg_y;
        auto col_width = (jw::k_board_wd - left) / k_stamp_columns;
        auto row_height = (jw::k_board_hgt - 2 * k_marg_y) / rows;
        auto offset_x = col_width / 2.0f;
        auto offset_y = row_height / 2.0f;

        return rv::iota(0, n) | rv::transform(
            [&](int i) {
                return make_nth_stamp_viewport(i, left, top, col_width, row_height,
                    offset_x, offset_y);
            }
        ) | r::to<std::vector>();
    }

    void paint_stamps(QPainter& p, const std::vector<jw::hex_grid_viewport>& viewports,
            const std::vector<jw::hex_grid>& stamps) {

        for (const auto [viewport, stamp] : rv::zip(viewports, stamps)) {
            paint_hex_grid(p, stamp, k_stamp_grid_radius, viewport);
        }
    }

    std::optional<jw::hover_state> item_at_point(QPoint pt,
            const std::vector<jw::hex_grid_viewport>& viewports) {
        auto current_cell = jw::screen_loc_to_hex(
            from_qt_point(pt), k_params
        );

        if (is_on_hex_board(current_cell)) {
            return current_cell;
        }

        for (const auto& [i,stamp] : rv::enumerate(viewports)) {
            if (distance(stamp.origin, from_qt_point(pt)) < stamp.hex_radius * k_stamp_highlight_scale) {
                return static_cast<int>(i);
            }
        }

        return {};
    }

    jw::hex_grid place_stamp(const jw::hex_coords& hex, const jw::hex_grid& stamp) {
        jw::hex_grid placed_stamp;
        auto neighborhood = jw::neighbors({ 0,0 }, true);
        for (const auto& offset : neighborhood |
                rv::filter([&](auto h) {return stamp.contains(h); })) {
            auto board_hex = hex + offset;
            if (!is_on_hex_board(board_hex)) {
                continue;
            }
            placed_stamp[board_hex] = stamp.at(offset);
        }
        return placed_stamp;
    }

    void paint_stamp_selection_hilite(QPainter& p, int stamp_index, 
            const std::vector<jw::hex_grid_viewport>& stamps,
            QColor color, float thickness) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(color, thickness));
        QRectF hilite = pad(
            to_qt_point(stamps[stamp_index].origin),
            stamps[stamp_index].hex_radius * k_stamp_highlight_scale
        );
        p.drawEllipse(hilite);
    }

    void paint_stamp_hilite(QPainter& p, const jw::hex_coords& hex,
            const jw::hex_grid& stamp) {

        for (const auto& [loc, color] : place_stamp(hex, stamp)) {
            p.setBrush( Qt::NoBrush );
            p.setPen(k_stamp_shadow_color);
            auto poly = cell_polygon(loc, k_params, 0.7);
            p.drawPolygon(poly);
        }

    }

    int three_color_xor(int a, int b) {
        // Encode empty as 0 and the three colors as 1, 2, 3 for bitwise XOR.
        return ((a + 1) ^ (b + 1)) - 1;
    }

    void apply_stamp(const jw::hex_coords& hex, jw::hex_grid& board, const jw::hex_grid& stamp) {
        for (const auto& [loc, stamp_cell] : place_stamp(hex, stamp)) {
            int board_cell = board.contains(loc) ? board.at(loc) : k_empty_cell;
            auto new_cell = three_color_xor(stamp_cell, board_cell);
            if (new_cell >= 0) {
                board[loc] = new_cell;
            } else {
                board.erase(loc);
            }
        }
    }
}

jw::game_board::game_board(QWidget* parent) : QWidget(parent), solved_message_(new QLabel(this)) {

    setMouseTracking(true);
    setFocusPolicy(Qt::ClickFocus);
    solved_message_->setAlignment(Qt::AlignCenter);
    solved_message_->setAttribute(Qt::WA_TransparentForMouseEvents);
    solved_message_->setStyleSheet(
        "background-color: #073b4c; color: white; border-radius: 10px;"
        "padding: 8px 18px; font-size: 18px;");
    solved_message_->hide();

}


void jw::game_board::paintEvent(QPaintEvent*) {

    QPainter p(this);
    p.fillRect(rect(), k_bkgd_color);
    p.setRenderHint(QPainter::Antialiasing);
    
    if (!state_) {
        return;
    }

    const auto& tiles = mode_ == board_mode::edit ? state_->lvl_def.initial_configuration
                                                  : state_->state.current_tiles_;
    paint_hex_grid(p, tiles, k_board_sz, k_params);
    paint_hex_grid(p, state_->lvl_def.target, k_board_sz, k_target_hud_params);
    paint_stamps(p, stamps_viewports_, state_->lvl_def.stamps);

    const auto& curr_stamp = state_->state.current_stamp_;
    if (curr_stamp) {
        paint_stamp_selection_hilite(
            p, *curr_stamp, stamps_viewports_, Qt::black, k_selected_stamp_outline_width
        );
    }

    if (hover_item_) {
        std::visit(
            overloaded{
                [&](const hex_coords& hex) {
                    if (!curr_stamp) {
                        return;
                    }
                    paint_stamp_hilite(p, hex, state_->lvl_def.stamps.at(*curr_stamp));
                },
                [&](int stamp_index) {
                    if (curr_stamp && *curr_stamp == stamp_index) {
                        return;
                    }
                    paint_stamp_selection_hilite(
                        p, stamp_index, stamps_viewports_, Qt::white, k_hovered_stamp_outline_width
                    );
                }
            },
            *hover_item_
        );
    }

}

void jw::game_board::set(const flipper_level& lvl, bool has_next_level, board_mode mode) {

    mode_ = mode;
    state_ = level_state{
        lvl,
        game_state {
            lvl.initial_configuration,
            std::nullopt,
            lvl.initial_configuration == lvl.target
        }
    };
    stamps_viewports_ = make_stamp_viewports(lvl.stamps.size());
    hover_item_.reset();
    has_next_level_ = has_next_level;
    solved_message_->setText(has_next_level ? tr("<b>Puzzle solved</b><br>Click to continue")
                                           : tr("<b>All puzzles solved</b>"));
    solved_message_->adjustSize();
    solved_message_->move(qRound(k_params.origin.x) - solved_message_->width() / 2,
                          qRound(k_params.origin.y - k_board_sz * k_cell_sz * 1.5f));
    solved_message_->setVisible(mode != board_mode::edit && state_->state.is_solved_);
    update();

}

void jw::game_board::mouseMoveEvent(QMouseEvent* event) {

    if (!state_ || mode_ == board_mode::edit || state_->state.is_solved_) {
        return;
    }
    hover_item_ = item_at_point(event->position().toPoint(), stamps_viewports_);
    update();
}

void jw::game_board::leaveEvent(QEvent*) {
    hover_item_.reset();
    update();
}

void jw::game_board::edit_at(point position) {
    auto cycle_cell = [this](hex_grid& grid, hex_coords cell) {
        auto [it, inserted] = grid.try_emplace(cell, 0);
        if (!inserted && ++it->second > k_max_color_index) {
            grid.erase(it);
        }
        emit level_edited(state_->lvl_def);
        update();
    };

    auto& level = state_->lvl_def;
    const auto initial = screen_loc_to_hex(position, k_params);
    if (is_on_hex_board(initial)) {
        cycle_cell(level.initial_configuration, initial);
        return;
    }
    const auto target = screen_loc_to_hex(position, k_target_hud_params);
    if (is_on_hex_board(target)) {
        cycle_cell(level.target, target);
        return;
    }
    static const auto stamp_cells = hex_grid_cells(k_stamp_grid_radius);
    for (size_t i = 0; i < stamps_viewports_.size(); ++i) {
        const auto cell = screen_loc_to_hex(position, stamps_viewports_[i]);
        if (stamp_cells.contains(cell)) {
            cycle_cell(level.stamps[i], cell);
            return;
        }
    }
}

void jw::game_board::mousePressEvent(QMouseEvent* event) {
    QWidget::mousePressEvent(event);

    if (!state_) {
        return;
    }
    if (mode_ == board_mode::edit) {
        if (event->button() == Qt::LeftButton) {
            event->accept();
            edit_at(from_qt_point(event->position().toPoint()));
        }
        return;
    }

    if (state_->state.is_solved_) {
        event->accept();
        if (has_next_level_) {
            emit advance_requested();
        }
        return;
    }

    auto item = item_at_point(event->position().toPoint(), stamps_viewports_);
    if (item) {
        std::visit(
            overloaded{
                [&](const hex_coords& hex) {
                    if (!state_->state.current_stamp_) {
                        return;
                    }
                    apply_stamp(
                        hex,
                        state_->state.current_tiles_,
                        state_->lvl_def.stamps.at(*state_->state.current_stamp_)
                    );
                    if (state_->state.current_tiles_ == state_->lvl_def.target) {
                        state_->state.is_solved_ = true;
                        state_->state.current_stamp_.reset();
                        hover_item_.reset();
                        solved_message_->show();
                        emit solved();
                    }

                },
                [&](int stamp_index) {
                    state_->state.current_stamp_ = stamp_index;
                }
            },
            *item
        );
        update();
    }
}


