#include "hex_paint.hpp"
#include "flipper.hpp"
#include <QPainter>

namespace jw {
    QPolygonF cell_polygon(const hex_coords& hex, const hex_grid_viewport& params, double scale) {
        QPolygonF polygon;
        polygon.reserve(6);
        for (auto vertex : hexagon_vertices(hex, params, scale))
            polygon.append({vertex.x, vertex.y});
        return polygon;
    }

    void paint_tiles(QPainter& p, const hex_grid& tiles, const hex_grid_viewport& params) {
        static const std::array<QBrush, k_max_color_index + 1> palette{
            QColor::fromString("#ef476f"), QColor::fromString("#ffd166"), QColor::fromString("#06d6a0")
        };
        for (const auto& [loc, color] : tiles) {
            if (color < 0 || color > k_max_color_index) continue;
            p.setBrush(palette[color]);
            p.drawPolygon(cell_polygon(loc, params));
        }
    }

    void paint_hex_grid(QPainter& p, const hex_grid& tiles, int sz, const hex_grid_viewport& params) {
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(Qt::white);
        p.setPen(QPen(Qt::black, 1.0f));

        for (const auto& hex : hex_grid_cells(sz)) {
            p.drawPolygon(cell_polygon(hex, params));
        }

        paint_tiles(p, tiles, params);
    }

}
