#include "placement.hpp"

const jw::hex_set& jw::board_cells() {
    static const auto cells = hex_grid_cells(k_board_sz);
    return cells;
}

jw::placement jw::place_stamp(hex_coords center, const hex_grid& stamp) {
    static const auto offsets = neighbors({0, 0}, true);
    placement result;
    for (const auto offset : offsets) {
        const auto color = tile_at(stamp, offset);
        if (!is_color(color)) continue;
        const auto position = center + offset;
        if (board_cells().contains(position)) result.tiles.emplace(position, color);
        else result.clipped = true;
    }
    return result;
}

void jw::apply_stamp(hex_coords center, hex_grid& board, const hex_grid& stamp) {
    for (const auto& [position, color] : place_stamp(center, stamp).tiles) {
        const auto current = tile_at(board, position);
        if (current != tile::empty && !is_color(current)) continue;
        const auto result = static_cast<tile>(static_cast<unsigned>(current) ^ static_cast<unsigned>(color));
        if (result != tile::empty) board[position] = result;
        else board.erase(position);
    }
}
