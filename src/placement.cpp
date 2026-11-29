#include "placement.hpp"

const jw::hex_set& jw::board_cells() {
    static const auto cells = hex_grid_cells(k_board_sz);
    return cells;
}

jw::placement jw::place_stamp(hex_coords center, const hex_grid& stamp) {
    static const auto offsets = neighbors({0, 0}, true);
    placement result;
    for (const auto offset : offsets) {
        const auto cell = stamp.find(offset);
        if (cell == stamp.end()) continue;
        const auto position = center + offset;
        if (board_cells().contains(position)) result.tiles.emplace(position, cell->second);
        else result.clipped = true;
    }
    return result;
}

unsigned jw::color_bits(int color) {
    return static_cast<unsigned>(color + 1);
}

void jw::apply_stamp(hex_coords center, hex_grid& board, const hex_grid& stamp) {
    for (const auto& [position, color] : place_stamp(center, stamp).tiles) {
        const auto tile = board.find(position);
        const auto bits = color_bits(color) ^ (tile == board.end() ? 0u : color_bits(tile->second));
        if (bits) board[position] = static_cast<int>(bits - 1);
        else board.erase(position);
    }
}
