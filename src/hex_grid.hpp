#pragma once

#include <array>
#include <vector>
#include <unordered_set>
#include <unordered_map>

/*------------------------------------------------------------------------------------------------*/

namespace jw {

    namespace detail {
        size_t hash_combine(size_t seed, int v);
    }

    // 2D point
    struct point {
        float x;
        float y;
    };

    point operator+(const point& lhs, const point& rhs);
    point operator-(const point& lhs, const point& rhs);

    struct hex_grid_viewport {
        point origin; // screen location of the center hex{0,0}...
        float hex_radius;
        bool pointy_top;
    };

    // hex coordinates in the "axial" style discussed here:
    // https://www.redblobgames.com/grids/hexagon
    struct hex_coords {
        int q;
        int r;

        bool operator==(const hex_coords& rhs) const {
            return q == rhs.q && r == rhs.r;
        }
    };

    hex_coords operator+(const hex_coords& lhs, const hex_coords& rhs);
    hex_coords operator-(const hex_coords& lhs, const hex_coords& rhs);

    struct hash_hex {
        inline size_t operator()(const hex_coords& h) const {
            const size_t seed = detail::hash_combine(0, h.q);
            return detail::hash_combine(seed, h.r);
        }
    };

    using hex_set = std::unordered_set<hex_coords, hash_hex>;

    template<typename T>
    using hex_map = std::unordered_map<hex_coords, T, hash_hex>;

    enum class tile : unsigned {
        empty   = 0b00,
        color_1 = 0b01,
        color_2 = 0b10,
        color_3 = 0b11,
        hole    = 4,
        wall    = 8
    };

    constexpr bool is_color(tile value) {
        return value >= tile::color_1 && value <= tile::color_3;
    }

    constexpr bool is_terrain(tile value) {
        return value == tile::hole || value == tile::wall;
    }

    using hex_grid = hex_map<tile>;

    // Missing cells in a sparse grid have the value tile::empty.
    tile tile_at(const hex_grid& grid, hex_coords cell);
    bool same_tiles(const hex_grid& lhs, const hex_grid& rhs);

    // returns the center of the hex in pixels...
    point hex_to_screen_loc(const hex_coords& hex, const hex_grid_viewport& params);
    hex_coords screen_loc_to_hex(const point& pt, const hex_grid_viewport& params);
    std::array<point, 6> hexagon_vertices(
        const hex_coords& hex, const hex_grid_viewport& params, double scale = 1.0
    );
    std::vector<hex_coords> neighbors(const hex_coords& hex, bool include_center = false);
    hex_set hex_grid_cells(int sz);

}
