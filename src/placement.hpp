#pragma once

#include "flipper.hpp"

namespace jw {
    constexpr int k_board_sz = 4;
    constexpr int k_stamp_grid_radius = 1;

    const hex_set& board_cells();
    struct placement {
        hex_grid tiles;
        bool clipped = false;
    };
    placement place_stamp(hex_coords center, const hex_grid& stamp);
    // Empty is encoded as 0 and the three colors as 1, 2 and 3.
    unsigned color_bits(int color);
    void apply_stamp(hex_coords center, hex_grid& board, const hex_grid& stamp);
}
