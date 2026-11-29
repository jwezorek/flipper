#pragma once

#include "placement.hpp"
#include <functional>
#include <stop_token>

namespace jw {
    struct solution_move {
        std::size_t stamp;
        hex_coords center;
        bool clipped;
        bool operator==(const solution_move&) const = default;
    };
    enum class search_status { unfinished, unsolvable, minimum };
    struct solution {
        search_status status = search_status::unfinished;
        std::vector<solution_move> moves;
    };
    struct level_analysis {
        solution overall;
        solution edge_free;
    };
    level_analysis analyze_level(const flipper_level& level, std::stop_token stop = {},
        const std::function<void(const level_analysis&)>& progress = {});
}
