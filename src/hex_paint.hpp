#pragma once

#include "hex_grid.hpp"
#include <QPolygonF>

class QPainter;

namespace jw {
    QPolygonF cell_polygon(const hex_coords& hex, const hex_grid_viewport& params, double scale = 1.0);
    void paint_tiles(QPainter& painter, const hex_grid& tiles, const hex_grid_viewport& params);
    void paint_hex_grid(QPainter& painter, const hex_grid& tiles, int radius, const hex_grid_viewport& params);
}
