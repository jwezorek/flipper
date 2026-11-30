#pragma once

#include <string>
#include <vector>
#include <optional>
#include "hex_grid.hpp"

namespace jw {

    constexpr int k_max_color_index = 2;

    struct flipper_level {
        hex_grid initial_configuration;
        hex_grid target;
        std::vector<hex_grid> stamps;
        std::optional<int> max_moves;
    };

    struct stamp_application {
        int stamp;
        hex_coords center;
    };

    struct game_state {
        hex_grid current_tiles_;
        std::optional<int> current_stamp_;
        bool is_solved_ = false;
        std::vector<stamp_application> history;
    };

    struct level_state {
        flipper_level lvl_def;
        game_state state;
    };

    std::vector<flipper_level> from_json(const std::string& path);
    void to_json(const std::vector<flipper_level>& levels, const std::string& path);

}
