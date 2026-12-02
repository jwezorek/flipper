#include "placement.hpp"

const jw::hex_set& jw::board_cells() {
    static const auto cells = hex_grid_cells(k_board_sz);
    return cells;
}

jw::placement jw::place_stamp(hex_coords center, const hex_grid& stamp, const hex_grid& board) {
    static const auto offsets = neighbors({0, 0}, true);
    placement result;
    for (const auto offset : offsets) {
        const auto stamp_tile = tile_at(stamp, offset);
        if (stamp_tile == tile::hole) continue;
        const auto position = center + offset;
        if (!board_cells().contains(position)) {
            // Only a colored cell beyond the edge counts towards clipping analysis.
            if (is_color(stamp_tile)) result.clipped = true;
            continue;
        }
        const auto surface = tile_at(board, position);
        if (surface == tile::wall) result.blockers.insert(position);
        else if (stamp_tile == tile::empty) result.blanks.insert(position);
        else if (surface != tile::hole && is_color(stamp_tile)) result.tiles.emplace(position, stamp_tile);
    }
    return result;
}

bool jw::apply_stamp(hex_coords center, hex_grid& board, const hex_grid& stamp) {
    const auto placement = place_stamp(center, stamp, board);
    if (!placement.blockers.empty()) return false;
    for (const auto& [position, color] : placement.tiles) {
        const auto current = tile_at(board, position);
        const auto result = static_cast<tile>(static_cast<unsigned>(current) ^ static_cast<unsigned>(color));
        if (result != tile::empty) board[position] = result;
        else board.erase(position);
    }
    return true;
}
