#include "level_solver.hpp"

#include <algorithm>
#include <array>
#include <bitset>
#include <limits>
#include <unordered_map>

namespace {
    using namespace jw;
    constexpr int cell_count = 1 + 3 * k_board_sz * (k_board_sz + 1);
    constexpr int bit_count = 2 * cell_count;
    using mask = std::bitset<bit_count>;

    int changed_cells(mask effect) {
        // Align the two color bit planes, then discard the upper plane.
        return static_cast<int>(((effect | (effect >> cell_count)) << cell_count).count());
    }

    struct board_encoding {
        std::vector<hex_coords> cells;
        hex_map<int> index;

        board_encoding() {
            for (int q = -k_board_sz; q <= k_board_sz; ++q) {
                for (int r = -k_board_sz; r <= k_board_sz; ++r) {
                    if (board_cells().contains({q, r})) {
                        index.emplace(hex_coords{q, r}, static_cast<int>(cells.size()));
                        cells.push_back({q, r});
                    }
                }
            }
        }

        mask encode(const hex_grid& grid) const {
            mask result;
            for (const auto& [cell, color] : grid) {
                const auto it = index.find(cell);
                if (it == index.end()) continue;
                const auto bits = color_bits(color);
                result.set(it->second, bits & 1);
                result.set(it->second + cell_count, bits & 2);
            }
            return result;
        }
    };

    bool unchanged_outside_board(const hex_grid& from, const hex_grid& to) {
        for (const auto& [cell, color] : from) {
            if (!board_cells().contains(cell)) {
                const auto it = to.find(cell);
                if (it == to.end() || it->second != color) return false;
            }
        }
        return true;
    }

    struct candidate {
        solution_move move;
        mask effect;
    };

    struct problem {
        std::vector<candidate> moves;
        std::unordered_map<mask, std::size_t> by_effect;

        void add(candidate item) {
            if (item.effect.none()) return;
            const auto [it, inserted] = by_effect.emplace(item.effect, moves.size());
            if (inserted) moves.push_back(item);
            else if (moves[it->second].move.clipped && !item.move.clipped)
                moves[it->second] = item;
        }

        solution find_witness(mask goal, std::stop_token stop) const {
            // Each pivot carries the combination of independent original moves
            // that produced it. There can be at most two pivots per board cell.
            struct row { mask effect, combination; };
            std::array<row, bit_count> basis{};
            std::vector<std::size_t> independent;
            for (std::size_t i = 0; i < moves.size(); ++i) {
                if (stop.stop_requested()) return {};
                row next{moves[i].effect, {}};
                for (int bit = 0; bit < bit_count; ++bit) {
                    if (!next.effect[bit]) continue;
                    if (basis[bit].effect.none()) {
                        next.combination.set(independent.size());
                        independent.push_back(i);
                        basis[bit] = next;
                        break;
                    }
                    next.effect ^= basis[bit].effect;
                    next.combination ^= basis[bit].combination;
                }
            }
            mask combination;
            for (int bit = 0; bit < bit_count; ++bit) {
                if (!goal[bit]) continue;
                if (basis[bit].effect.none()) return {search_status::unsolvable, {}};
                goal ^= basis[bit].effect;
                combination ^= basis[bit].combination;
            }
            solution result;
            for (std::size_t i = 0; i < independent.size(); ++i)
                if (combination[i]) result.moves.push_back(moves[independent[i]].move);
            if (independent.size() == moves.size()) result.status = search_status::minimum;
            return result;
        }
    };

    class shortest_search {
        const problem& problem_;
        std::stop_token stop_;
        std::array<std::vector<std::size_t>, bit_count> covering_;
        std::vector<bool> excluded_;
        std::vector<solution_move> path_;
        int max_bits_ = 1;
        int max_cells_ = 1;

        int lower_bound(mask remaining) const {
            const int bits = static_cast<int>(remaining.count());
            return std::max((bits + max_bits_ - 1) / max_bits_,
                            (changed_cells(remaining) + max_cells_ - 1) / max_cells_);
        }

        bool search(mask remaining, int depth) {
            if (stop_.stop_requested() || lower_bound(remaining) > depth) return false;
            if (depth == 1) {
                const auto it = problem_.by_effect.find(remaining);
                if (it == problem_.by_effect.end() || excluded_[it->second]) return false;
                path_.push_back(problem_.moves[it->second].move);
                return true;
            }

            // Some move must flip each outstanding bit. Branch on the bit with
            // the fewest available moves. Excluding earlier siblings partitions
            // the candidate subsets without enumerating their permutations.
            int pivot = -1;
            auto fewest = std::numeric_limits<std::size_t>::max();
            for (int bit = 0; bit < bit_count; ++bit) {
                if (!remaining[bit]) continue;
                std::size_t count = 0;
                for (auto i : covering_[bit]) {
                    if (!excluded_[i] && ++count >= fewest) break;
                }
                if (!count) return false;
                if (count < fewest) {
                    fewest = count;
                    pivot = bit;
                }
            }
            if (pivot < 0) return true;
            std::vector<std::size_t> tried;
            for (auto i : covering_[pivot]) {
                if (stop_.stop_requested()) break;
                if (excluded_[i]) continue;
                excluded_[i] = true;
                tried.push_back(i);
                path_.push_back(problem_.moves[i].move);
                if (search(remaining ^ problem_.moves[i].effect, depth - 1)) return true;
                path_.pop_back();
            }
            for (auto i : tried) excluded_[i] = false;
            return false;
        }

    public:
        shortest_search(const problem& p, std::stop_token stop)
            : problem_(p), stop_(stop), excluded_(p.moves.size()) {}

        void optimize(mask goal, solution& result) {
            if (result.status != search_status::unfinished || stop_.stop_requested()) return;
            for (std::size_t i = 0; i < problem_.moves.size(); ++i) {
                if (stop_.stop_requested()) return;
                const auto& effect = problem_.moves[i].effect;
                for (int bit = 0; bit < bit_count; ++bit)
                    if (effect[bit]) covering_[bit].push_back(i);
                max_bits_ = std::max(max_bits_, static_cast<int>(effect.count()));
                max_cells_ = std::max(max_cells_, changed_cells(effect));
            }
            const int lower = lower_bound(goal);
            for (int depth = lower; depth < result.moves.size(); ++depth) {
                if (search(goal, depth)) {
                    result.moves = std::move(path_);
                    break;
                }
                if (stop_.stop_requested()) return;
            }
            result.status = search_status::minimum;
        }
    };
}

jw::level_analysis jw::analyze_level(const flipper_level& level, std::stop_token stop,
        const std::function<void(const level_analysis&)>& progress) {
    if (stop.stop_requested()) return {};
    if (level.initial_configuration == level.target)
        return {{search_status::minimum, {}}, {search_status::minimum, {}}};
    if (!unchanged_outside_board(level.initial_configuration, level.target) ||
        !unchanged_outside_board(level.target, level.initial_configuration))
        return {{search_status::unsolvable, {}}, {search_status::unsolvable, {}}};

    static const board_encoding board;
    const mask goal = board.encode(level.initial_configuration) ^ board.encode(level.target);
    problem all, free;
    for (std::size_t stamp = 0; stamp < level.stamps.size(); ++stamp) {
        for (auto center : board.cells) {
            if (stop.stop_requested()) return {};
            const auto placement = place_stamp(center, level.stamps[stamp]);
            candidate item{{stamp, center, placement.clipped}, board.encode(placement.tiles)};
            all.add(item);
            if (!placement.clipped) free.add(item);
        }
    }
    level_analysis result{all.find_witness(goal, stop), free.find_witness(goal, stop)};
    if (stop.stop_requested()) return result;
    if (!result.edge_free.moves.empty() && result.edge_free.moves.size() <= result.overall.moves.size())
        result.overall.moves = result.edge_free.moves;
    if (progress) progress(result);
    shortest_search(free, stop).optimize(goal, result.edge_free);
    // Every edge-free effect occurs in all. Equal sizes mean identical
    // move spaces, even when a clipped placement duplicated a fitting one.
    if (free.moves.size() == all.moves.size()) return {result.edge_free, result.edge_free};
    if (!result.edge_free.moves.empty() && result.edge_free.moves.size() <= result.overall.moves.size())
        result.overall.moves = result.edge_free.moves;
    if (progress && !stop.stop_requested()) progress(result);
    shortest_search(all, stop).optimize(goal, result.overall);
    return result;
}
