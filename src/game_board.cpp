#include "game_board.hpp"
#include "edit_mode.hpp"
#include "main_window.hpp"
#include "hex_grid.hpp"
#include "hex_paint.hpp"
#include "move_text.hpp"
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
    
    constexpr float k_selected_stamp_outline_width = 3.0f;
    constexpr float k_hovered_stamp_outline_width = 1.0f;
    constexpr float k_cell_sz = 45.0f;
    constexpr float k_stamp_cell_radius = 30.0f;
    constexpr float k_stamp_highlight_scale = 2 * jw::k_stamp_grid_radius + 1 + 1.0f / 3.0f;
    constexpr int k_stamp_columns = 2;
    constexpr float k_left_marg_x = 110.0f;
    constexpr float k_middle_marg_x = 0.0f;
    constexpr float k_marg_y = 30.0f;
    constexpr bool k_pointy_hexes = false;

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

    QRectF pad(QPointF p, float amount) {
        return QRectF(p.x() - amount, p.y() - amount, 2.0f * amount, 2.0f * amount);
    }

    jw::hex_grid_viewport make_nth_stamp_viewport(int i, float left, float top, 
            float col_width, float row_height, float offset_x, float offset_y) {

        auto col = i % k_stamp_columns;
        auto row = i / k_stamp_columns;
        auto x = left + (col * col_width) + offset_x;
        auto y = top + (row * row_height) + offset_y;

        return jw::hex_grid_viewport{
            jw::point{ x, y },
            std::clamp((row_height / 2 - 18) / k_stamp_highlight_scale, 1.0f, k_stamp_cell_radius),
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
            paint_hex_grid(p, stamp, jw::k_stamp_grid_radius, viewport);
        }
    }

    std::optional<jw::hover_state> item_at_point(QPoint pt, const jw::hex_grid& tiles,
            const std::vector<jw::hex_grid_viewport>& viewports) {
        if (const auto cell = jw::pick_board_cell(from_qt_point(pt), tiles, k_params)) {
            return *cell;
        }

        for (const auto& [i,stamp] : rv::enumerate(viewports)) {
            if (distance(stamp.origin, from_qt_point(pt)) < stamp.hex_radius * k_stamp_highlight_scale) {
                return static_cast<int>(i);
            }
        }

        return {};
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

    void paint_stamp_hilite(QPainter& p, const jw::placement& placement, const jw::hex_grid& board) {
        p.save();
        p.setBrush(Qt::NoBrush);
        const int alpha = placement.blockers.empty() ? 155 : 72;
        p.setPen(QPen(QColor(0, 0, 0, alpha), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        for (const auto& [cell, color] : placement.tiles)
            p.drawPolygon(cell_polygon(cell, k_params, 0.7));

        for (const auto cell : placement.holes) {
            const bool raised = tile_at(board, cell) == jw::tile::wall;
            auto polygon = cell_polygon(cell, k_params, 0.7);
            if (raised) polygon.translate(0, -jw::terrain_depth);
            QColor ink = raised ? Qt::white : Qt::black;
            ink.setAlpha(alpha);
            p.setPen(QPen(ink, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            for (qsizetype i = 0; i < polygon.size(); ++i) {
                const auto& corner = polygon[i];
                const auto& previous = polygon[(i + polygon.size() - 1) % polygon.size()];
                const auto& next = polygon[(i + 1) % polygon.size()];
                p.drawPolyline(QPolygonF{corner + 0.20 * (previous - corner), corner,
                                         corner + 0.20 * (next - corner)});
            }
        }
        for (const auto cell : placement.blockers) {
            const auto center = to_qt_point(hex_to_screen_loc(cell, k_params)) - QPointF(0, jw::terrain_depth);
            const QPointF diagonal(9, 9), opposite(9, -9);
            const QLineF cross[]{QLineF(center - diagonal, center + diagonal),
                                 QLineF(center - opposite, center + opposite)};
            p.setPen(QPen(Qt::black, 6, Qt::SolidLine, Qt::RoundCap));
            p.drawLines(cross, 2);
            p.setPen(QPen(Qt::white, 3, Qt::SolidLine, Qt::RoundCap));
            p.drawLines(cross, 2);
        }
        p.restore();
    }

}

jw::game_board::game_board(QWidget* parent) : QWidget(parent), solved_message_(new QLabel(this)),
        move_counter_(new QLabel(this)) {

    setMouseTracking(true);
    setFocusPolicy(Qt::ClickFocus);
    solved_message_->setAlignment(Qt::AlignCenter);
    solved_message_->setAttribute(Qt::WA_TransparentForMouseEvents);
    solved_message_->setStyleSheet(
        "background-color: #073b4c; color: white; border-radius: 10px;"
        "padding: 8px 18px; font-size: 18px;");
    solved_message_->hide();
    move_counter_->setObjectName("moveCounter");
    move_counter_->setAttribute(Qt::WA_TransparentForMouseEvents);
    move_counter_->setStyleSheet("color: white; font-size: 16px; font-weight: bold;");
    move_counter_->move(16, 174);
    move_counter_->hide();

}


void jw::game_board::paintEvent(QPaintEvent*) {

    QPainter p(this);
    p.fillRect(rect(), board_background);
    p.setRenderHint(QPainter::Antialiasing);
    
    if (!state_) {
        return;
    }

    const auto& tiles = mode_ == board_mode::edit ? state_->lvl_def.initial_configuration
                                                  : state_->state.current_tiles_;
    paint_hex_grid(p, tiles, k_board_sz, k_params);
    if (show_board_coordinates_) {
        p.save();
        auto font = p.font();
        font.setPixelSize(13);
        p.setFont(font);
        for (auto cell : board_cells()) {
            auto center = to_qt_point(hex_to_screen_loc(cell, k_params));
            const bool raised = tile_at(tiles, cell) == tile::wall;
            if (raised) center.ry() -= terrain_depth;
            p.setPen(raised ? Qt::white : Qt::black);
            p.drawText(pad(center, k_cell_sz * 0.66f), Qt::AlignCenter, axial_text(cell));
        }
        p.restore();
    }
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
                    if (!curr_stamp || move_limit_reached()) {
                        return;
                    }
                    paint_stamp_hilite(p, place_stamp(hex, state_->lvl_def.stamps.at(*curr_stamp), tiles), tiles);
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

void jw::game_board::set(const flipper_level& lvl, bool has_next_level, board_mode mode,
                         bool display_labels) {

    mode_ = mode;
    state_ = level_state{
        lvl,
        game_state {
            lvl.initial_configuration,
            std::nullopt,
            same_tiles(lvl.initial_configuration, lvl.target)
        }
    };
    stamps_viewports_ = make_stamp_viewports(lvl.stamps.size());
    while (stamp_labels_.size() > stamps_viewports_.size()) {
        delete stamp_labels_.back();
        stamp_labels_.pop_back();
    }
    for (std::size_t i = 0; i < stamps_viewports_.size(); ++i) {
        if (i == stamp_labels_.size()) {
            auto* label = new QLabel(stamp_label(i), this);
            label->setObjectName(QStringLiteral("stampLabel%1").arg(i + 1));
            label->setAttribute(Qt::WA_TransparentForMouseEvents);
            label->setStyleSheet("color: white; font-weight: bold;");
            label->adjustSize();
            stamp_labels_.push_back(label);
        }
        const auto& viewport = stamps_viewports_[i];
        auto* label = stamp_labels_[i];
        label->move(qRound(viewport.origin.x) - label->width() / 2,
                    qRound(viewport.origin.y + k_stamp_highlight_scale * viewport.hex_radius));
    }
    set_display_labels(display_labels);
    emit coordinates_changed({});
    hover_item_.reset();
    has_next_level_ = has_next_level;
    solved_message_->setText(has_next_level ? tr("<b>Puzzle solved</b><br>Click to continue")
                                           : tr("<b>All puzzles solved</b>"));
    solved_message_->adjustSize();
    solved_message_->move(qRound(k_params.origin.x) - solved_message_->width() / 2,
                          qRound(k_params.origin.y - k_board_sz * k_cell_sz * 1.5f));
    solved_message_->setVisible(mode != board_mode::edit && state_->state.is_solved_);
    refresh_move_counter();
    update();

}

bool jw::game_board::move_limit_reached() const {
    const auto limit = state_->lvl_def.max_moves;
    return limit && state_->state.history.size() >= static_cast<std::size_t>(*limit);
}

void jw::game_board::refresh_move_counter() {
    move_counter_->setVisible(mode_ == board_mode::play);
    const auto count = state_->state.history.size();
    const auto limit = state_->lvl_def.max_moves;
    auto text = limit ? tr("Move %1 / %2").arg(count).arg(*limit) : tr("Move %1").arg(count);
    if (move_limit_reached() && !state_->state.is_solved_) {
        text += count ? tr("\nCtrl+Z to undo") : tr("\nNo moves available");
    }
    move_counter_->setText(text);
    move_counter_->adjustSize();
}

void jw::game_board::undo_move() {
    if (!state_ || mode_ != board_mode::play || state_->state.history.empty()) return;
    auto& play = state_->state;
    const auto last = play.history.back();
    // Stamp colors combine with XOR, so repeating the application reverses it.
    apply_stamp(last.center, play.current_tiles_, state_->lvl_def.stamps.at(last.stamp));
    play.history.pop_back();
    play.current_stamp_ = last.stamp;
    play.is_solved_ = false;
    solved_message_->hide();
    refresh_move_counter();
    update();
}

void jw::game_board::set_display_labels(bool enabled) {
    show_board_coordinates_ = mode_ == board_mode::play && enabled;
    for (auto* label : stamp_labels_) label->setVisible(mode_ == board_mode::edit || enabled);
    update();
}

void jw::game_board::mouseMoveEvent(QMouseEvent* event) {

    if (!state_) return;
    if (mode_ == board_mode::edit) {
        const auto position = from_qt_point(event->position().toPoint());
        auto cell = pick_board_cell(position, state_->lvl_def.initial_configuration, k_params);
        if (!cell) cell = pick_board_cell(position, state_->lvl_def.target, k_target_hud_params);
        emit coordinates_changed(cell ? axial_text(*cell) : QString{});
        return;
    }
    if (state_->state.is_solved_) return;
    hover_item_ = item_at_point(event->position().toPoint(), state_->state.current_tiles_, stamps_viewports_);
    update();
}

void jw::game_board::leaveEvent(QEvent*) {
    emit coordinates_changed({});
    hover_item_.reset();
    update();
}

void jw::game_board::mousePressEvent(QMouseEvent* event) {
    QWidget::mousePressEvent(event);

    if (!state_) {
        return;
    }
    if (mode_ == board_mode::edit) {
        if (event->button() == Qt::LeftButton) {
            event->accept();
            const auto position = from_qt_point(event->position().toPoint());
            if (edit_cell_at(state_->lvl_def, position, k_params, k_target_hud_params, stamps_viewports_)) {
                emit level_edited(state_->lvl_def);
                update();
            }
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

    auto item = item_at_point(event->position().toPoint(), state_->state.current_tiles_, stamps_viewports_);
    if (item) {
        std::visit(
            overloaded{
                [&](const hex_coords& hex) {
                    if (!state_->state.current_stamp_ || move_limit_reached()) {
                        return;
                    }
                    if (!apply_stamp(
                        hex,
                        state_->state.current_tiles_,
                        state_->lvl_def.stamps.at(*state_->state.current_stamp_)
                    )) return;
                    state_->state.history.push_back({*state_->state.current_stamp_, hex});
                    if (same_tiles(state_->state.current_tiles_, state_->lvl_def.target)) {
                        state_->state.is_solved_ = true;
                        state_->state.current_stamp_.reset();
                        hover_item_.reset();
                        solved_message_->show();
                    }
                    refresh_move_counter();
                    if (state_->state.is_solved_) emit solved();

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


