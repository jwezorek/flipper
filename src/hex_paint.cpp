#include "hex_paint.hpp"
#include "placement.hpp"
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <utility>

namespace {
    constexpr std::array<QColor, 4> palette{
        QColor{255, 255, 255}, QColor{0xef, 0x47, 0x6f}, QColor{0xff, 0xd1, 0x66}, QColor{0x06, 0xd6, 0xa0}
    };
    constexpr QColor wall_color{72, 72, 72};

    void paint_wall(QPainter& p, const QPolygonF& base) {
        const auto top = base.translated(0, -jw::terrain_depth);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::black);
        for (qsizetype i = 0; i < base.size(); ++i) {
            const auto j = (i + 1) % base.size();
            // Clockwise vertices in screen space run right to left along the front.
            if (base[j].x() < base[i].x())
                p.drawPolygon(QPolygonF{base[i], base[j], top[j], top[i]});
        }
        p.setPen(QPen(Qt::black, 1));
        p.setBrush(wall_color);
        p.drawPolygon(top);
    }
}

namespace jw {
    std::optional<hex_coords> pick_board_cell(point position, const hex_grid& tiles,
                                               const hex_grid_viewport& params) {
        const auto raised = screen_loc_to_hex(position + point{0, terrain_depth}, params);
        if (board_cells().contains(raised) && tile_at(tiles, raised) == tile::wall) return raised;
        const auto base = screen_loc_to_hex(position, params);
        if (board_cells().contains(base)) return base;
        return std::nullopt;
    }

    QPolygonF cell_polygon(const hex_coords& hex, const hex_grid_viewport& params, double scale) {
        QPolygonF polygon;
        polygon.reserve(6);
        for (auto vertex : hexagon_vertices(hex, params, scale))
            polygon.append({vertex.x, vertex.y});
        return polygon;
    }

    void paint_tiles(QPainter& p, const hex_grid& tiles, const hex_grid_viewport& params) {
        for (const auto& [loc, color] : tiles) {
            if (!is_color(color)) continue;
            p.setBrush(palette[static_cast<unsigned>(color)]);
            p.drawPolygon(cell_polygon(loc, params));
        }
    }

    void paint_hex_grid(QPainter& p, const hex_grid& tiles, int sz, const hex_grid_viewport& params) {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        struct face {
            point center;
            QPolygonF polygon;
            tile value;
        };
        std::vector<face> faces;
        QPainterPath footprint;
        footprint.setFillRule(Qt::WindingFill);
        auto cells = hex_grid_cells(sz);
        // Legacy level files can contain colored cells outside the standard footprint.
        for (const auto& [hex, value] : tiles)
            if (is_color(value)) cells.insert(hex);
        faces.reserve(cells.size());
        for (auto hex : cells) {
            const auto value = tile_at(tiles, hex);
            if (value == tile::hole) continue;
            auto polygon = cell_polygon(hex, params);
            footprint.addPolygon(polygon);
            faces.push_back({hex_to_screen_loc(hex, params), std::move(polygon), value});
        }
        p.fillPath(footprint.translated(0, terrain_depth), board_background.darker(125));
        std::ranges::sort(faces, {}, [](const face& f) { return std::pair{f.center.y, f.center.x}; });
        for (const auto& f : faces) {
            if (f.value == tile::wall) {
                paint_wall(p, f.polygon);
            } else {
                p.setPen(QPen(Qt::black, 1));
                p.setBrush(palette[static_cast<unsigned>(f.value)]);
                p.drawPolygon(f.polygon);
            }
        }
        p.restore();
    }

}
