#include "pattern_search.hpp"
#include "board_layout.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstdlib>
#include <cstdint>
#include <map>

namespace {
    using namespace jw;
    using plane = std::uint64_t;
    static_assert(cell_count <= 64);

    struct colors {
        plane low = 0, high = 0;
        auto operator<=>(const colors&) const = default;
        colors operator^(colors other) const { return {low ^ other.low, high ^ other.high}; }
    };

    colors encode(const hex_grid& grid, const board_layout& board) {
        colors result;
        for (auto [cell, color] : grid) {
            if (!is_color(color)) continue;
            const plane bit = plane{1} << board.index.at(cell);
            const auto bits = static_cast<unsigned>(color);
            if (bits & 1) result.low |= bit;
            if (bits & 2) result.high |= bit;
        }
        return result;
    }

    // A patch contains the six neighbors in circular order, then its center.
    struct patch {
        plane mask = 0;
        std::array<plane, 7> bits{};
    };

    struct geometry : board_layout {
        std::array<std::vector<patch>, cell_count> patches_by_cell;
        std::unordered_set<plane> compact_subsets;
        const std::vector<hex_coords> offsets = neighbors({0, 0}, true);
        std::vector<hex_coords> centers = cells;

        geometry() {
            // Try equally good witnesses near the middle of the board first.
            std::stable_sort(centers.begin(), centers.end(), [](hex_coords a, hex_coords b) {
                auto distance = [](hex_coords c) {
                    return std::max({std::abs(c.q), std::abs(c.r), std::abs(c.q + c.r)});
                };
                return distance(a) < distance(b);
            });
            for (auto center : cells) {
                patch p;
                for (size_t i = 0; i < offsets.size(); ++i) {
                    auto at = index.find(center + offsets[i]);
                    if (at != index.end()) {
                        p.bits[i] = plane{1} << at->second;
                        p.mask |= p.bits[i];
                    }
                }
                for (plane bits = p.mask; bits; bits &= bits - 1)
                    patches_by_cell[std::countr_zero(bits)].push_back(p);
                for (plane subset = p.mask; subset; subset = (subset - 1) & p.mask)
                    compact_subsets.insert(subset);
            }
        }
    };

    struct shape_cell { int q, r; unsigned bits; };
    using shape = std::vector<shape_cell>;

    // Each axial coordinate spans at most three values in a seven-hex patch.
    // Removing the minimum of each coordinate gives a translation-invariant key.
    unsigned translated_key(const shape& tiles) {
        const int min_q = std::ranges::min_element(tiles, {}, &shape_cell::q)->q;
        const int min_r = std::ranges::min_element(tiles, {}, &shape_cell::r)->r;
        unsigned key = 0;
        for (const auto& [q, r, bits] : tiles)
            key |= bits << (2 * (3 * (q - min_q) + r - min_r));
        return key;
    }

    struct symmetry {
        unsigned key = 0;
        bool rotational = false, mirrored = false;
    };

    symmetry classify(unsigned code, const std::vector<hex_coords>& offsets) {
        shape tiles;
        int ring_runs = 0;
        for (int i = 0; i < 7; ++i) {
            const unsigned bits = (code >> (2 * i)) & 3;
            if (!bits) continue;
            tiles.push_back({offsets[i].q, offsets[i].r, bits});
            if (i < 6 && !(code & (3u << (2 * ((i + 5) % 6))))) ++ring_runs;
        }
        if (!(code >> 12) && ring_runs > 1) return {};

        const auto original = translated_key(tiles);
        symmetry result{original};
        for (int mirror = 0; mirror < 2; ++mirror) {
            for (int turn = 0; turn < 6; ++turn) {
                const auto image = translated_key(tiles);
                result.key = std::min(result.key, image);
                if (image == original) {
                    if (mirror) result.mirrored = true;
                    else if (turn) result.rotational = true;
                }
                for (auto& [q, r, color] : tiles) {
                    const int next_r = q + r;
                    q = -r;
                    r = next_r;
                }
            }
            for (auto& [q, r, color] : tiles) std::swap(q, r);
        }
        return result;
    }

    struct stamp_effect {
        colors bits;
        solution_move preferred;
        std::optional<solution_move> clipped;
    };

    struct search {
        const geometry& board;
        colors initial;
        const hex_grid& terrain;
        std::stop_token stop;
        const pattern_progress& progress;
        int depth;
        std::vector<stamp_effect> placements;
        std::vector<const stamp_effect*> path;
        std::optional<solution_move> padding_move;
        int padding_count = 0;
        std::unordered_map<unsigned, symmetry> shapes;
        std::map<unsigned, found_pattern> results;
        std::vector<colors> suffix;
        std::chrono::steady_clock::time_point next_update;
        bool changed = false;
        unsigned steps = 0;

        std::vector<found_pattern> snapshot() const {
            std::vector<found_pattern> patterns;
            patterns.reserve(results.size());
            for (const auto& [key, pattern] : results) patterns.push_back(pattern);
            std::stable_sort(patterns.begin(), patterns.end(), [](const auto& a, const auto& b) {
                const auto* left = matching_example(a, {});
                const auto* right = matching_example(b, {});
                return std::pair{left->clipped, left->moves.size()} < std::pair{right->clipped, right->moves.size()};
            });
            return patterns;
        }

        void publish_changes() {
            if (changed && progress && std::chrono::steady_clock::now() >= next_update) {
                progress(snapshot());
                changed = false;
                next_update = std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
            }
        }

        void save(found_pattern& result, colors state, bool centered, bool clipped,
                  const stamp_effect* substitute = nullptr, int padding = 0) {
            const auto count = path.size() + padding;
            if (count > static_cast<size_t>(depth)) return;
            auto it = std::ranges::find_if(result.examples, [&](const pattern_example& e) {
                return e.centered == centered && e.clipped == clipped;
            });
            if (it != result.examples.end() && it->moves.size() <= count) return;

            pattern_example example{terrain, {}, centered, clipped};
            for (plane bits = state.low | state.high; bits; bits &= bits - 1) {
                const int i = std::countr_zero(bits);
                const int color = ((state.low >> i) & 1) + 2 * ((state.high >> i) & 1);
                example.target.emplace(board.cells[i], static_cast<tile>(color));
            }
            example.moves.reserve(count);
            if (padding) example.moves.insert(example.moves.end(), padding, *padding_move);
            for (const auto* placement : path)
                example.moves.push_back(placement == substitute ? *placement->clipped : placement->preferred);
            if (it == result.examples.end()) result.examples.push_back(std::move(example));
            else *it = std::move(example);
            changed = true;
        }

        void consider(colors state) {
            const plane occupied = state.low | state.high;
            if (!occupied || state == initial || std::popcount(occupied) > 7) return;
            const auto& patches = board.patches_by_cell[std::countr_zero(occupied)];
            auto patch = std::ranges::find_if(patches, [occupied](const auto& p) {
                return (occupied & ~p.mask) == 0;
            });
            if (patch == patches.end()) return;
            unsigned code = 0;
            for (size_t i = 0; i < patch->bits.size(); ++i) {
                const auto bit = patch->bits[i];
                const unsigned color = bool(state.low & bit) + 2u * bool(state.high & bit);
                code |= color << (2 * i);
            }
            auto [cached, fresh] = shapes.try_emplace(code);
            if (fresh) cached->second = classify(code, board.offsets);
            const auto& sym = cached->second;
            if (!sym.rotational && !sym.mirrored) return;
            auto entry = results.try_emplace(sym.key, sym.key, sym.rotational, sym.mirrored,
                std::vector<pattern_example>{}).first;
            auto& result = entry->second;
            hex_coords sum{};
            for (plane bits = occupied; bits; bits &= bits - 1) {
                sum = sum + board.cells[std::countr_zero(bits)];
            }
            const bool centered = sum == hex_coords{0, 0};
            const bool clipped = std::ranges::any_of(path, [](auto p) { return p->preferred.clipped; });
            save(result, state, centered, clipped);
            if (!clipped) {
                auto alt = std::ranges::find_if(path, [](auto p) { return p->clipped.has_value(); });
                if (alt != path.end()) save(result, state, centered, true, *alt);
                else if (padding_move) save(result, state, centered, true, nullptr, padding_count);
            }
            if (next_update == std::chrono::steady_clock::time_point{}) publish_changes();
        }

        void prepare_deeper_search() {
            // Sweep across the board so that earlier cells become final quickly.
            std::stable_sort(placements.begin(), placements.end(), [](const auto& a, const auto& b) {
                return std::countr_zero(a.bits.low | a.bits.high) <
                       std::countr_zero(b.bits.low | b.bits.high);
            });
            suffix.resize(placements.size() + 1);
            for (size_t i = placements.size(); i-- > 0;) {
                const auto effect = placements[i].bits;
                suffix[i] = {suffix[i + 1].low | effect.low, suffix[i + 1].high | effect.high};
            }
        }

        void visit(size_t first, colors state, int remaining) {
            // XOR commutes and identical effects cancel. Each subset suffices once.
            for (size_t i = first; i + remaining <= placements.size(); ++i) {
                if (stop.stop_requested()) return;
                if ((++steps & 1023u) == 0) publish_changes();
                // Bits no later stamp can flip must already fit in one patch.
                const plane fixed = (state.low & ~suffix[i].low) | (state.high & ~suffix[i].high);
                if (fixed && !board.compact_subsets.contains(fixed)) break;
                const auto& placement = placements[i];
                auto next = state ^ placement.bits;
                path.push_back(&placement);
                if (remaining == 1) consider(next);
                else visit(i + 1, next, remaining - 1);
                path.pop_back();
            }
        }
    };
}

const jw::pattern_example* jw::matching_example(const found_pattern& pattern,
        pattern_filters filters, int depth) {
    const pattern_example* best = nullptr;
    for (const auto& example : pattern.examples) {
        if (example.centered ? !filters.centered : !filters.off_center) continue;
        if (example.clipped ? !filters.clipped : !filters.edge_free) continue;
        if (static_cast<int>(example.moves.size()) > depth) continue;
        if (!best || std::pair{example.clipped, example.moves.size()} <
                     std::pair{best->clipped, best->moves.size()}) best = &example;
    }
    return best;
}

std::vector<jw::found_pattern> jw::find_patterns(const flipper_level& level, int requested_depth,
        std::stop_token stop, const pattern_progress& progress) {
    const int depth = std::min({requested_depth, maximum_pattern_depth, level.max_moves.value_or(maximum_pattern_depth)});
    if (depth <= 0 || stop.stop_requested()) return {};
    static const geometry board;
    hex_grid terrain;
    for (auto [cell, value] : level.initial_configuration) {
        if (is_terrain(value)) terrain.emplace(cell, value);
        // An off-board color can never be part of a playable pattern.
        else if (is_color(value) && !board.index.contains(cell)) return {};
    }
    search finder{board, encode(level.initial_configuration, board), terrain, stop, progress, depth};
    std::map<colors, size_t> by_effect;
    for (size_t stamp = 0; stamp < level.stamps.size(); ++stamp) {
        for (auto center : board.centers) {
            if (stop.stop_requested()) return {};
            const auto p = place_stamp(center, level.stamps[stamp], level.initial_configuration);
            if (!p.blockers.empty()) continue;
            solution_move move{stamp, center, p.clipped};
            // Outside the odd-parity subset of effects, a clipped no-op or a
            // pair of identical clipped moves is the cheapest way to use an edge.
            if (p.clipped && (!finder.padding_move || p.tiles.empty())) {
                finder.padding_move = move;
                finder.padding_count = p.tiles.empty() ? 1 : 2;
            }
            if (p.tiles.empty()) continue;
            const auto effect = encode(p.tiles, board);
            auto [it, fresh] = by_effect.emplace(effect, finder.placements.size());
            if (fresh) finder.placements.push_back({effect, move, {}});
            auto& placement = finder.placements[it->second];
            if (move.clipped && !placement.clipped) placement.clipped = move;
            if (!move.clipped && placement.preferred.clipped) placement.preferred = move;
        }
    }
    // Publish one-move results in the original, center-first placement order.
    for (const auto& placement : finder.placements) {
        if (stop.stop_requested()) break;
        finder.path.push_back(&placement);
        finder.consider(finder.initial ^ placement.bits);
        finder.path.pop_back();
    }
    if (depth > 1 && !stop.stop_requested()) {
        finder.prepare_deeper_search();
        for (int d = 2; d <= depth && !stop.stop_requested(); ++d)
            finder.visit(0, finder.initial, d);
    }
    return finder.snapshot();
}
