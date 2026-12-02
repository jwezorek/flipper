#pragma once

#include "hex_grid.hpp"
#include <QColor>
#include <QPolygonF>
#include <optional>

class QPainter;

namespace jw {
    inline constexpr QColor board_background{0x11, 0x8a, 0xb2};
    inline constexpr int terrain_depth = 4;

    std::optional<hex_coords> pick_board_cell(point position, const hex_grid& tiles,
                                               const hex_grid_viewport& params);
    QPolygonF cell_polygon(const hex_coords& hex, const hex_grid_viewport& params, double scale = 1.0);
    void paint_tiles(QPainter& painter, const hex_grid& tiles, const hex_grid_viewport& params);
    void paint_hex_grid(QPainter& painter, const hex_grid& tiles, int radius, const hex_grid_viewport& params);
}
