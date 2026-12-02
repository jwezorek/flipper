#include "flipper.hpp"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <stdexcept>

namespace {
    constexpr char k_initial_configuration_key[] = "initial_configuration";
    constexpr char k_target_key[] = "target";
    constexpr char k_stamps_key[] = "stamps";
    constexpr char k_max_moves_key[] = "max_moves";
    constexpr char k_q_key[] = "q";
    constexpr char k_r_key[] = "r";
    constexpr char k_color_key[] = "color";
    constexpr char k_terrain_key[] = "terrain";

    enum class grid_kind { board, stamp };

    QJsonArray require_array(const QJsonValue& value, const char* name) {
        if (!value.isArray()) {
            throw std::runtime_error(std::string(name) + " must be an array");
        }
        return value.toArray();
    }

    int integer(const QJsonObject& object, const char* key) {
        const auto value = object.value(key);
        const int result = value.toInt();
        if (!value.isDouble() || value.toDouble() != result) {
            throw std::runtime_error(std::string(key) + " must be an integer in the int range");
        }
        return result;
    }

    // Level files use zero-based color indices.
    jw::tile read_color(int color) {
        if (color < 0 || color > 2) {
            throw std::runtime_error("Color index out of range: " + std::to_string(color));
        }
        return static_cast<jw::tile>(color + 1);
    }

    jw::tile read_tile(const QJsonObject& cell, grid_kind kind) {
        if (cell.contains(k_color_key) == cell.contains(k_terrain_key)) {
            throw std::runtime_error("A hex must specify exactly one of color and terrain");
        }
        if (cell.contains(k_color_key)) return read_color(integer(cell, k_color_key));
        const auto terrain = cell.value(k_terrain_key).toString();
        if (terrain == "hole") return jw::tile::hole;
        if (terrain == "wall") {
            if (kind == grid_kind::stamp) throw std::runtime_error("Stamps cannot contain walls");
            return jw::tile::wall;
        }
        throw std::runtime_error("Terrain must be hole or wall");
    }

    jw::hex_grid read_grid(const QJsonValue& value, const char* name, grid_kind kind = grid_kind::board) {
        jw::hex_grid grid;
        for (const auto& entry : require_array(value, name)) {
            const auto cell = entry.toObject();
            const jw::hex_coords coords{integer(cell, k_q_key), integer(cell, k_r_key)};
            if (!grid.emplace(coords, read_tile(cell, kind)).second) {
                throw std::runtime_error(std::string("Duplicate hex location in ") + name);
            }
        }
        return grid;
    }

    void share_board_terrain(jw::hex_grid& initial, jw::hex_grid& target) {
        auto copy_terrain = [](const jw::hex_grid& from, jw::hex_grid& to) {
            for (const auto& [coords, tile] : from) {
                if (!jw::is_terrain(tile)) continue;
                auto& other = to[coords];
                if (other != jw::tile::empty && other != tile) {
                    throw std::runtime_error("Board terrain conflicts at (" + std::to_string(coords.q) +
                                             ", " + std::to_string(coords.r) + ")");
                }
                other = tile;
            }
        };
        copy_terrain(initial, target);
        copy_terrain(target, initial);
    }

    QJsonArray write_grid(const jw::hex_grid& grid, grid_kind kind = grid_kind::board) {
        QJsonArray cells;
        for (const auto& [coords, tile] : grid) {
            if (tile == jw::tile::empty) continue;
            QJsonObject cell{{k_q_key, coords.q}, {k_r_key, coords.r}};
            if (jw::is_color(tile)) {
                cell.insert(k_color_key, static_cast<int>(tile) - 1);
            } else if (tile == jw::tile::hole) {
                cell.insert(k_terrain_key, "hole");
            } else if (tile == jw::tile::wall) {
                if (kind == grid_kind::stamp) throw std::runtime_error("Stamps cannot contain walls");
                cell.insert(k_terrain_key, "wall");
            } else {
                throw std::runtime_error("Unsupported tile in level file");
            }
            cells.append(cell);
        }
        return cells;
    }

    std::runtime_error file_error(const QFileDevice& file) {
        return std::runtime_error((file.fileName() + ": " + file.errorString()).toStdString());
    }
}

std::vector<jw::flipper_level> jw::from_json(const std::string& path) {
    QFile file(QString::fromStdString(path));
    if (!file.open(QIODevice::ReadOnly)) {
        throw file_error(file);
    }
    const auto bytes = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        throw file_error(file);
    }
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(bytes, &error);
    if (error.error != QJsonParseError::NoError) {
        throw std::runtime_error(path + " at byte " + std::to_string(error.offset) +
                                 ": " + error.errorString().toStdString());
    }
    if (!document.isArray()) {
        throw std::runtime_error("Expected an array of levels");
    }

    std::vector<flipper_level> levels;
    for (const auto& entry : document.array()) {
        const auto object = entry.toObject();
        flipper_level level{read_grid(object.value(k_initial_configuration_key), k_initial_configuration_key),
                            read_grid(object.value(k_target_key), k_target_key), {}};
        share_board_terrain(level.initial_configuration, level.target);
        if (object.contains(k_max_moves_key)) {
            level.max_moves = integer(object, k_max_moves_key);
            if (*level.max_moves < 0) throw std::runtime_error("max_moves must be non-negative");
        }
        for (const auto& stamp : require_array(object.value(k_stamps_key), k_stamps_key)) {
            level.stamps.push_back(read_grid(stamp, "stamp", grid_kind::stamp));
        }
        levels.push_back(std::move(level));
    }
    return levels;
}

void jw::to_json(const std::vector<flipper_level>& levels, const std::string& path) {
    QJsonArray entries;
    for (const auto& level : levels) {
        QJsonArray stamps;
        for (const auto& stamp : level.stamps) {
            stamps.append(write_grid(stamp, grid_kind::stamp));
        }
        auto initial = level.initial_configuration;
        auto target = level.target;
        share_board_terrain(initial, target);
        QJsonObject entry{{k_initial_configuration_key, write_grid(initial)},
                          {k_target_key, write_grid(target)}, {k_stamps_key, stamps}};
        if (level.max_moves) entry.insert(k_max_moves_key, *level.max_moves);
        entries.append(entry);
    }

    const auto bytes = QJsonDocument(entries).toJson();
    QSaveFile file(QString::fromStdString(path));
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        throw file_error(file);
    }
}
