#pragma once

#include "level_solver.hpp"

namespace jw {
    struct pattern_example {
        hex_grid target;
        std::vector<solution_move> moves;
        bool centered;
        bool clipped;
    };

    struct found_pattern {
        unsigned key;
        bool rotational;
        bool mirrored;
        std::vector<pattern_example> examples;
    };

    struct pattern_filters {
        bool centered = true;
        bool off_center = true;
        bool edge_free = true;
        bool clipped = true;
    };

    constexpr int default_pattern_depth = 3;
    constexpr int maximum_pattern_depth = 12;
    const pattern_example* matching_example(const found_pattern& pattern, pattern_filters filters,
        int depth = maximum_pattern_depth);
    using pattern_progress = std::function<void(std::vector<found_pattern>)>;
    std::vector<found_pattern> find_patterns(const flipper_level& level, int depth,
        std::stop_token stop = {}, const pattern_progress& progress = {});
    inline std::vector<found_pattern> find_patterns(const flipper_level& level, std::stop_token stop = {}) {
        return find_patterns(level, default_pattern_depth, stop);
    }
}
