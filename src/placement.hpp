#pragma once

#include "flipper.hpp"

namespace jw {
    constexpr int k_board_sz = 4;
    constexpr int k_stamp_grid_radius = 1;

    const hex_set& board_cells();
    struct placement {
        // Keep the unobstructed parts of a blocked move for its hover preview.
        hex_grid tiles;
        hex_set blanks;
        hex_set blockers;
        bool clipped = false;
    };
    placement place_stamp(hex_coords center, const hex_grid& stamp, const hex_grid& board = {});
    bool apply_stamp(hex_coords center, hex_grid& board, const hex_grid& stamp);
}
