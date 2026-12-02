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

    jw::hex_grid read_grid(const QJsonValue& value, const char* name) {
        jw::hex_grid grid;
        for (const auto& entry : require_array(value, name)) {
            const auto cell = entry.toObject();
            const jw::hex_coords coords{integer(cell, k_q_key), integer(cell, k_r_key)};
            if (!grid.emplace(coords, read_color(integer(cell, k_color_key))).second) {
                throw std::runtime_error(std::string("Duplicate hex location in ") + name);
            }
        }
        return grid;
    }

    QJsonArray write_grid(const jw::hex_grid& grid) {
        QJsonArray cells;
        for (const auto& [coords, color] : grid) {
            if (color == jw::tile::empty) continue;
            if (!jw::is_color(color)) throw std::runtime_error("Unsupported tile in level file");
            cells.append(QJsonObject{{k_q_key, coords.q}, {k_r_key, coords.r},
                                     {k_color_key, static_cast<int>(color) - 1}});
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
        if (object.contains(k_max_moves_key)) {
            level.max_moves = integer(object, k_max_moves_key);
            if (*level.max_moves < 0) throw std::runtime_error("max_moves must be non-negative");
        }
        for (const auto& stamp : require_array(object.value(k_stamps_key), k_stamps_key)) {
            level.stamps.push_back(read_grid(stamp, "stamp"));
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
            stamps.append(write_grid(stamp));
        }
        QJsonObject entry{{k_initial_configuration_key, write_grid(level.initial_configuration)},
                          {k_target_key, write_grid(level.target)}, {k_stamps_key, stamps}};
        if (level.max_moves) entry.insert(k_max_moves_key, *level.max_moves);
        entries.append(entry);
    }

    const auto bytes = QJsonDocument(entries).toJson();
    QSaveFile file(QString::fromStdString(path));
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        throw file_error(file);
    }
}
