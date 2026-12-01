#pragma once

#include "placement.hpp"

namespace jw {
    constexpr int cell_count = 1 + 3 * k_board_sz * (k_board_sz + 1);

    struct board_layout {
        std::vector<hex_coords> cells;
        hex_map<int> index;

        board_layout() {
            for (int q = -k_board_sz; q <= k_board_sz; ++q) {
                for (int r = -k_board_sz; r <= k_board_sz; ++r) {
                    if (board_cells().contains({q, r})) {
                        index.emplace(hex_coords{q, r}, static_cast<int>(cells.size()));
                        cells.push_back({q, r});
                    }
                }
            }
        }
    };
}
