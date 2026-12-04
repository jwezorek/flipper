#include "main_window.hpp"
#include "edit_mode.hpp"
#include "level_solver.hpp"
#include "pattern_gallery.hpp"
#include "pattern_search.hpp"
#include <QClipboard>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QFile>
#include <QPlainTextEdit>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTest>
#include <algorithm>
#include <stdexcept>

namespace {
    using jw::tile::color_1, jw::tile::color_2, jw::tile::color_3;

    const QPoint first_stamp{942, 360};
    const QPoint center{470, 360};
    const QPoint above_center{470, 282};

    void click(jw::game_board& board, QPoint position) {
        QTest::mouseMove(&board, position);
        QTest::mouseClick(&board, Qt::LeftButton, Qt::NoModifier, position);
    }

    QPlainTextEdit* visible_moves_window() {
        for (auto* widget : QApplication::topLevelWidgets()) {
            if (widget->isVisible() && widget->objectName() == "solutionMoves")
                return qobject_cast<QPlainTextEdit*>(widget);
        }
        return nullptr;
    }

    const jw::found_pattern* pattern_with_target(const std::vector<jw::found_pattern>& patterns,
                                                const jw::hex_grid& target) {
        for (const auto& pattern : patterns)
            for (const auto& example : pattern.examples)
                if (example.target == target) return &pattern;
        return nullptr;
    }

    QCheckBox* filter_box(QDialog& dialog, const QString& label) {
        for (auto* box : dialog.findChildren<QCheckBox*>())
            if (box->text() == label) return box;
        return nullptr;
    }
}

class level_tests : public QObject {
    Q_OBJECT

private slots:
    void only_an_explicit_stamp_hole_clears_a_wall() {
        using enum jw::tile;
        const jw::hex_grid terrain{{{0, 0}, wall}, {{0, -1}, hole}};
        auto board = terrain;
        jw::hex_grid stamp{{{0, -1}, color_2}, {{0, 1}, color_1}};
        jw::apply_stamp({0, 0}, board, stamp);
        QVERIFY(board == terrain);
        stamp[{0, 0}] = empty;
        jw::apply_stamp({0, 0}, board, stamp);
        QVERIFY(board == terrain);
        stamp[{0, 0}] = hole;
        jw::apply_stamp({0, 0}, board, stamp);
        auto expected = terrain;
        expected[{0, 1}] = color_1;
        QVERIFY(board == expected);
    }

    void blocked_click_preserves_the_previous_move_for_undo() {
        const jw::hex_grid terrain{{{1, 0}, jw::tile::wall}};
        auto target = terrain;
        target[{0, -1}] = color_1;
        jw::main_window window({jw::flipper_level{terrain, target, {{{{0, 0}, color_1}}}, 2}});
        window.show();
        auto* board = window.findChild<jw::game_board*>();
        auto* counter = board->findChild<QLabel*>("moveCounter");
        QSignalSpy solved(board, &jw::game_board::solved);
        click(*board, first_stamp);
        click(*board, {470, 204});
        QCOMPARE(counter->text(), QString("Move 1 / 2"));
        click(*board, center);
        QCOMPARE(counter->text(), QString("Move 1 / 2"));
        QTest::keyClick(board, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(counter->text(), QString("Move 0 / 2"));
        click(*board, above_center);
        QCOMPARE(solved.count(), 1);
        QCOMPARE(counter->text(), QString("Move 1 / 2"));
    }

    void hover_classifies_all_seven_positions_on_a_blocked_move() {
        using enum jw::tile;
        const jw::hex_grid board{{{0, 0}, wall}, {{1, 0}, wall}, {{1, -1}, wall},
                                 {{0, -1}, hole}, {{-1, 0}, hole}};
        const jw::hex_grid stamp{{{0, 0}, color_2}, {{1, -1}, hole}, {{0, -1}, color_1},
                                 {{0, 1}, color_3}};
        const auto preview = jw::place_stamp({0, 0}, stamp, board);
        const jw::hex_set collisions{{0, 0}, {1, 0}};
        const jw::hex_set holes{{1, -1}};
        const jw::hex_grid outlines{{{0, 1}, color_3}};
        QVERIFY(preview.blockers == collisions);
        QVERIFY(preview.holes == holes);
        QVERIFY(preview.tiles == outlines);
        QVERIFY(!preview.clipped);
    }

    void empty_tiles_preserve_sparse_stamp_behavior() {
        const jw::hex_coords edge{4, 0};
        const jw::hex_grid stamp{{{0, 0}, color_2}, {{1, 0}, jw::tile::empty}};
        const jw::hex_grid yellow{{edge, color_2}};
        const auto placement = jw::place_stamp(edge, stamp);
        QVERIFY(!placement.clipped);
        QVERIFY(placement.tiles == yellow);

        jw::hex_grid board{{edge, jw::tile::empty}};
        QVERIFY(jw::same_tiles(board, {}));
        jw::apply_stamp(edge, board, stamp);
        QVERIFY(board == yellow);
        jw::apply_stamp(edge, board, {{{0, 0}, color_1}});
        QCOMPARE(board.at(edge), color_3);
        jw::apply_stamp(edge, board, {{{0, 0}, color_3}});
        QVERIFY(board.empty());
        QCOMPARE(jw::tile_at(board, edge), jw::tile::empty);
    }

    void loads_bundled_standard_levels() {
        const char* path = ":/levels/standard.json";
        QVERIFY(QFile::exists(path));
        QVERIFY(!jw::from_json(path).empty());
    }

    void bundled_move_limits_match_shortest_solutions() {
        const auto work = QFINDTESTDATA("../levels/work.json");
        QVERIFY(!work.isEmpty());
        for (const auto& path : {QString(":/levels/standard.json"), work}) {
            const auto levels = jw::from_json(path.toStdString());
            QVERIFY(!levels.empty());
            for (const auto& level : levels) {
                const auto answer = jw::analyze_level(level).overall;
                QVERIFY(answer.status == jw::search_status::minimum);
                // work.json also contains an empty, unlimited editor level.
                if (path == work && level.initial_configuration.empty() && level.target.empty()) {
                    QVERIFY(!level.max_moves.has_value());
                    QVERIFY(answer.moves.empty());
                    continue;
                }
                QVERIFY(level.max_moves.has_value());
                QCOMPARE(*level.max_moves, static_cast<int>(answer.moves.size()));
            }
        }
    }

    void undo_restores_a_move_after_reaching_the_edited_limit() {
        const jw::hex_grid pink{{{0, 0}, color_1}};
        jw::main_window window({jw::flipper_level{{}, pink, {pink}}});
        window.show();
        auto* board = window.findChild<jw::game_board*>();
        auto* counter = board->findChild<QLabel*>("moveCounter");
        QVERIFY(counter && counter->isVisible());
        QTest::keyClick(board, Qt::Key_E);
        QVERIFY(!counter->isVisible());
        auto* limit = window.findChild<QSpinBox*>("maxMoves");
        QVERIFY(limit && limit->isVisible());
        limit->setValue(1);
        QTest::keyClick(limit, Qt::Key_E);
        QSignalSpy solved(board, &jw::game_board::solved);
        click(*board, center);
        click(*board, first_stamp);
        QCOMPARE(counter->text(), QString("Move 0 / 1"));
        click(*board, above_center);
        QVERIFY(counter->text().contains("Move 1 / 1"));
        QVERIFY(counter->text().contains("Ctrl+Z"));
        click(*board, above_center);
        click(*board, center);
        QCOMPARE(solved.count(), 0);
        QTest::keyClick(board, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(counter->text(), QString("Move 0 / 1"));
        QTest::keyClick(board, Qt::Key_Z, Qt::ControlModifier);
        click(*board, center);
        QCOMPARE(solved.count(), 1);
        QCOMPARE(counter->text(), QString("Move 1 / 1"));
    }

    void terrain_cutouts_and_walls_survive_stamp_preview() {
        using jw::tile::hole, jw::tile::wall;
        const jw::hex_grid terrain{{{0, -4}, hole}, {{0, -1}, hole}, {{0, 0}, wall}, {{1, 0}, wall}};
        auto target = terrain;
        target[{0, 1}] = color_1;
        const jw::hex_grid stamp{{{0, 0}, hole}, {{0, 1}, color_1}, {{1, 0}, color_2}};
        auto open_stamp = stamp;
        open_stamp[{1, 0}] = hole;
        open_stamp[{-1, 0}] = hole;
        open_stamp[{0, -1}] = color_3;
        jw::game_board board;
        board.resize(jw::k_board_wd, jw::k_board_hgt);
        board.set({terrain, target, {stamp, open_stamp}});
        board.show();
        auto snapshot = [&] {
            QImage image(board.size(), QImage::Format_RGB32);
            board.render(&image);
            return image;
        };
        const auto plain = snapshot();
        const auto background = plain.pixelColor(5, 5);
        QCOMPARE(plain.pixelColor(above_center), background);
        QCOMPARE(plain.pixelColor(470, 48), background);
        QCOMPARE(plain.pixelColor(first_stamp), background);
        QCOMPARE(plain.pixelColor(100, 73), background);
        const auto shadow = plain.pixelColor(470, 245);
        QVERIFY(shadow != background && shadow.blue() > shadow.red());
        QCOMPARE(plain.pixelColor(470, 249), background);
        const auto wall_top = plain.pixelColor(center);
        QVERIFY(wall_top.red() == wall_top.green() && wall_top.red() > 0 && wall_top.red() < 128);
        QCOMPARE(plain.pixelColor(470, 319), wall_top);
        QCOMPARE(plain.pixelColor(470, 397), QColor(Qt::black));

        click(board, first_stamp);
        QTest::mouseMove(&board, center);
        const auto preview = snapshot();
        const QRect wall_corner(498, 353, 7, 7);
        QVERIFY(preview.copy(wall_corner) != plain.copy(wall_corner));
        QCOMPARE(preview.pixelColor(center), wall_top);
        QVERIFY(preview.pixelColor(538, 395) != plain.pixelColor(538, 395));
        const QRect blank_corner(495, 276, 12, 12);
        QCOMPARE(preview.copy(blank_corner), plain.copy(blank_corner));
        QCOMPARE(preview.pixelColor(470, 309), plain.pixelColor(470, 309));
        const QRect colored_edge(461, 406, 19, 8);
        QVERIFY(preview.copy(colored_edge) != plain.copy(colored_edge));

        click(board, {1168, 360});
        QTest::mouseMove(&board, center);
        const auto legal = snapshot();
        const QRect floor_corner(430, 318, 8, 7);
        QCOMPARE(preview.copy(floor_corner), plain.copy(floor_corner));
        QVERIFY(legal.copy(floor_corner) != plain.copy(floor_corner));
        QCOMPARE(legal.copy(blank_corner), plain.copy(blank_corner));
        QCOMPARE(legal.pixelColor(538, 395), plain.pixelColor(538, 395));
        QVERIFY(legal.pixelColor(470, 410).lightness() < preview.pixelColor(470, 410).lightness());
    }

    void display_key_labels_every_playable_hex_and_stamp() {
        const jw::hex_grid pink{{{0, 0}, color_1}};
        jw::main_window window({jw::flipper_level{pink, {}, {pink}}});
        window.show();
        auto* board = window.findChild<jw::game_board*>();
        auto* stamp = board->findChild<QLabel*>("stampLabel1");
        QVERIFY(stamp && !stamp->isVisible());
        QVERIFY(!window.findChild<QCheckBox*>("playStampLabels"));
        QVERIFY(!window.findChild<QCheckBox*>("playCoordinates"));
        const auto plain = board->grab().toImage();
        QTest::keyClick(board, Qt::Key_S);
        QTest::keyClick(board, Qt::Key_C);
        QCOMPARE(board->grab().toImage(), plain);
        QTest::keyClick(board, Qt::Key_D);
        QVERIFY(stamp->isVisible());
        const auto labeled = board->grab().toImage();
        const jw::hex_grid_viewport viewport{{470, 360}, 45, false};
        for (auto cell : jw::board_cells()) {
            const auto pos = jw::hex_to_screen_loc(cell, viewport);
            const QRect interior(qRound(pos.x) - 24, qRound(pos.y) - 24, 48, 48);
            QVERIFY2(plain.copy(interior) != labeled.copy(interior),
                     qPrintable(QString("Missing label at (%1, %2)").arg(cell.q).arg(cell.r)));
        }
        QTest::keyClick(board, Qt::Key_D);
        QVERIFY(!stamp->isVisible());
        QCOMPARE(board->grab().toImage(), plain);
    }

    void remembers_play_display_across_modes_and_levels() {
        const jw::hex_grid pink{{{0, 0}, color_1}};
        const jw::flipper_level level{{}, {{{0, 0}, color_1}, {{0, -1}, color_1}}, {pink, {}}};
        jw::main_window window({level, level});
        window.show();
        QPointer<jw::game_board> board = window.findChild<jw::game_board*>();
        auto* first = board->findChild<QLabel*>("stampLabel1");
        auto* second = board->findChild<QLabel*>("stampLabel2");
        QVERIFY(first && second);
        QVERIFY(!first->isVisible() && !second->isVisible());

        QTest::keyClick(&window, Qt::Key_E);
        QVERIFY(first->isVisible() && second->isVisible());
        QTest::keyClick(board, Qt::Key_D);
        auto* path = window.findChild<QLineEdit*>("levelPath");
        QTest::keyClicks(path, "d");
        QCOMPARE(path->text(), QString("d"));
        QVERIFY(first->isVisible() && second->isVisible());
        QTest::keyClick(&window, Qt::Key_E);
        QVERIFY(!first->isVisible() && !second->isVisible());

        click(*board, first_stamp);
        click(*board, center);
        QTest::keyClick(board, Qt::Key_D);
        QVERIFY(first->isVisible() && second->isVisible());
        QSignalSpy solved(board, &jw::game_board::solved);
        click(*board, above_center);
        QCOMPARE(solved.count(), 1);
        click(*board, center);
        QTRY_VERIFY(board.isNull());
        auto* next = window.findChild<jw::game_board*>();
        second = next->findChild<QLabel*>("stampLabel2");
        QVERIFY(second && second->isVisible());
        QTest::keyClick(&window, Qt::Key_D);
        QVERIFY(!second->isVisible());
    }

    void solver_requires_clearance_for_walls_and_skips_board_holes() {
        const jw::hex_grid terrain{{{1, 0}, jw::tile::wall}, {{-1, 0}, jw::tile::hole}};
        auto target = terrain;
        target[{0, 0}] = color_1;
        jw::hex_grid stamp{{{0, 0}, color_1}, {{-1, 0}, color_2}};
        const auto blocked = jw::analyze_level({terrain, target, {stamp}});
        for (const auto* answer : {&blocked.overall, &blocked.edge_free})
            QCOMPARE(answer->status, jw::search_status::unsolvable);

        stamp[{1, 0}] = jw::tile::hole;
        const auto allowed = jw::analyze_level({terrain, target, {stamp}});
        for (const auto* answer : {&allowed.overall, &allowed.edge_free}) {
            QCOMPARE(answer->status, jw::search_status::minimum);
            QCOMPARE(answer->moves.size(), 1u);
            const auto& move = answer->moves.front();
            QVERIFY(!move.clipped);
            auto replay = terrain;
            QVERIFY(jw::apply_stamp(move.center, replay, stamp));
            QVERIFY(replay == target);
        }
    }

    void generated_patterns_retain_terrain_and_only_use_legal_moves() {
        jw::hex_grid terrain{{{1, 0}, jw::tile::hole}};
        for (auto [q, r] : jw::board_cells())
            if (std::max({std::abs(q), std::abs(r), std::abs(q + r)}) == jw::k_board_sz)
                terrain.emplace(jw::hex_coords{q, r}, jw::tile::wall);
        const jw::hex_grid stamp{{{0, 0}, color_1}, {{1, 0}, color_2}};
        const auto patterns = jw::find_patterns({terrain, terrain, {stamp}, 3}, 3);
        auto centered = terrain;
        centered[{0, 0}] = color_1;
        QVERIFY(pattern_with_target(patterns, centered));
        for (const auto& pattern : patterns) {
            for (const auto& example : pattern.examples) {
                // Every clipped placement overlaps the surrounding wall.
                QVERIFY(!example.clipped);
                auto replay = terrain;
                for (const auto& move : example.moves) {
                    QVERIFY(!move.clipped);
                    QVERIFY(jw::apply_stamp(move.center, replay, stamp));
                }
                QVERIFY(replay == example.target);
            }
        }
    }

    void solves_and_replays_both_placement_rules() {
        const jw::hex_grid red{{{0, 0}, color_1}}, yellow{{{0, 0}, color_2}}, green{{{0, 0}, color_3}};
        const jw::hex_grid pair{{{0, 0}, color_1}, {{1, 0}, color_1}};
        const jw::hex_grid boundary{{{4, 0}, color_1}};
        auto check = [](const jw::flipper_level& level, int overall, int edge_free) {
            const auto result = jw::analyze_level(level);
            auto replay = [&](const jw::solution& answer, int expected, bool allow_clipping) {
                if (expected < 0) {
                    QVERIFY(answer.status == jw::search_status::unsolvable);
                    QVERIFY(answer.moves.empty());
                    return;
                }
                QVERIFY(answer.status == jw::search_status::minimum);
                QCOMPARE(answer.moves.size(), static_cast<std::size_t>(expected));
                auto board = level.initial_configuration;
                for (const auto& move : answer.moves) {
                    QVERIFY(jw::board_cells().contains(move.center));
                    const auto& stamp = level.stamps.at(move.stamp);
                    QCOMPARE(move.clipped, jw::place_stamp(move.center, stamp).clipped);
                    QVERIFY(allow_clipping || !move.clipped);
                    jw::apply_stamp(move.center, board, stamp);
                }
                QVERIFY(board == level.target);
            };
            replay(result.overall, overall, overall != edge_free);
            replay(result.edge_free, edge_free, false);
        };
        check({boundary, boundary, {}}, 0, 0);
        check({{}, boundary, {{}}}, -1, -1);
        check({red, yellow, {red}}, -1, -1);
        check({red, boundary, {red}}, 2, 2);
        check({{}, boundary, {pair, red}}, 1, 1);
        check({{}, boundary, {pair}}, 1, -1);
        check({{}, boundary, {pair, yellow, green}}, 1, 2);
        check({{}, {{{-2, 0}, color_3}, {{0, 0}, color_3}, {{1, -2}, color_3}}, {red, yellow, green}}, 3, 3);
        check({{}, boundary, {jw::hex_grid{{{1, 0}, color_1}}}}, 1, 1);
        // Coordinates outside the playable board can occur in loaded JSON.
        check({{{{10, 0}, color_1}}, boundary, {red}}, -1, -1);
        check({{{{10, 0}, color_1}}, {{{10, 0}, color_1}, {{4, 0}, color_1}}, {red}}, 1, 1);
    }

    void solver_replay_with_reserved_tiles_data() {
        QTest::addColumn<jw::tile>("reserved");
        QTest::addColumn<bool>("color_neighbor");
        QTest::newRow("beside-wall") << jw::tile::wall << true;
        QTest::newRow("beside-hole") << jw::tile::hole << true;
        QTest::newRow("replace-wall") << jw::tile::wall << false;
        QTest::newRow("replace-hole") << jw::tile::hole << false;
    }

    void solver_replay_with_reserved_tiles() {
        QFETCH(jw::tile, reserved);
        QFETCH(bool, color_neighbor);
        const jw::hex_grid stamp{{{0, 0}, color_1}, {{-1, 0}, jw::tile::hole}};
        const jw::hex_grid initial{{{0, 0}, reserved}};
        auto target = initial;
        target[color_neighbor ? jw::hex_coords{1, 0} : jw::hex_coords{0, 0}] = color_1;
        const jw::flipper_level level{initial, target, {stamp}};
        const auto result = jw::analyze_level(level);
        for (const auto* answer : {&result.overall, &result.edge_free}) {
            QVERIFY(answer->status != jw::search_status::unfinished);
            if (answer->status == jw::search_status::unsolvable) QVERIFY(answer->moves.empty());
            auto replay = initial;
            for (const auto& move : answer->moves)
                jw::apply_stamp(move.center, replay, level.stamps.at(move.stamp));
            const bool reached_target = jw::same_tiles(replay, target);
            QCOMPARE(reached_target, color_neighbor);
            QCOMPARE(answer->status == jw::search_status::minimum, reached_target);
        }
    }

    void finds_a_pattern_that_requires_twelve_moves() {
        const jw::hex_grid yellow{{{0, 0}, color_2}}, pink{{{0, 0}, color_1}};
        jw::flipper_level level{yellow, {}, {pink}};
        for (jw::hex_coords cell : {jw::hex_coords{-4, 0}, {-4, 2}, {-4, 4}, {-2, -2},
                                    {-2, 4}, {0, -4}, {0, 4}, {2, -4}, {2, 2},
                                    {4, -4}, {4, -2}, {4, 0}})
            level.initial_configuration.emplace(cell, color_1);
        const auto patterns = jw::find_patterns(level, 12);
        const auto* singleton = pattern_with_target(patterns, yellow);
        QVERIFY(singleton);
        const auto* example = jw::matching_example(*singleton, {});
        QVERIFY(example);
        QCOMPARE(example->moves.size(), 12u);
        auto replay = level.initial_configuration;
        for (const auto& move : example->moves)
            jw::apply_stamp(move.center, replay, level.stamps.at(move.stamp));
        QVERIFY(replay == yellow);
        level.max_moves = 11;
        QVERIFY(!pattern_with_target(jw::find_patterns(level, 12), yellow));
        level.max_moves = 0;
        QVERIFY(jw::find_patterns(level, 12).empty());
    }

    void groups_matching_examples_and_distinguishes_touching_from_clipping() {
        const jw::hex_grid pink{{{0, 0}, color_1}}, pair{{{0, 0}, color_1}, {{1, 0}, color_1}};
        const auto patterns = jw::find_patterns({{}, {}, {pair, pink}}, 1);
        QCOMPARE(patterns.size(), 2u);
        const auto* singleton = pattern_with_target(patterns, pink);
        QVERIFY(singleton);
        QVERIFY(singleton->rotational && singleton->mirrored);
        const auto* middle = jw::matching_example(*singleton, {true, false, true, false});
        QVERIFY(middle && middle->target == pink);
        const auto* edge = jw::matching_example(*singleton, {false, true, false, true});
        QVERIFY(edge && edge->clipped && !edge->centered);
        QCOMPARE(edge->moves.size(), 1u);
        const auto move = edge->moves.front();
        QCOMPARE(move.stamp, 0u);
        QVERIFY(move.clipped);
        QVERIFY(!jw::board_cells().contains(move.center + jw::hex_coords{1, 0}));
        const jw::hex_grid expected{{move.center, color_1}};
        QVERIFY(edge->target == expected);
        QVERIFY(jw::matching_example(*singleton, {false, true, true, false}));
        // The shape has both a centered example and a clipped example, but no centered clipped one.
        QVERIFY(!jw::matching_example(*singleton, {true, false, false, true}));

        const jw::hex_grid yellow{{{0, 0}, color_2}}, boundary{{{4, 0}, color_1}}, green_boundary{{{4, 0}, color_3}};
        const auto touching = jw::find_patterns({boundary, {}, {yellow}}, 1);
        const auto* green = pattern_with_target(touching, green_boundary);
        QVERIFY(green);
        QVERIFY(jw::matching_example(*green, {false, true, true, false}));
        QVERIFY(!jw::matching_example(*green, {true, true, false, true}));
    }

    void prefers_edge_free_examples_then_fewer_moves_within_the_chosen_depth() {
        const jw::hex_grid pink{{{0, 0}, color_1}}, yellow{{{0, 0}, color_2}}, green{{{0, 0}, color_3}};
        const jw::hex_grid pair{{{0, 0}, color_1}, {{1, 0}, color_1}};
        const auto patterns = jw::find_patterns({{}, {}, {pair, yellow, green}}, 2);
        const auto* singleton = pattern_with_target(patterns, pink);
        QVERIFY(singleton);
        const auto* preferred = jw::matching_example(*singleton, {});
        QVERIFY(preferred && !preferred->clipped);
        QCOMPARE(preferred->moves.size(), 2u);
        const auto* shallow = jw::matching_example(*singleton, {}, 1);
        QVERIFY(shallow && shallow->clipped);
        QCOMPARE(shallow->moves.size(), 1u);
        const auto* clipped = jw::matching_example(*singleton, {true, true, false, true});
        QVERIFY(clipped && clipped->clipped);
        QCOMPARE(clipped->moves.size(), 1u);
    }

    void counts_clipped_moves_even_when_their_xor_effect_cancels() {
        const jw::hex_grid yellow{{{0, 0}, color_2}};
        const jw::pattern_filters centered_and_clipped{true, false, false, true};
        auto check = [&](const jw::hex_grid& stamp, int depth) {
            const jw::flipper_level level{{}, {}, {yellow, stamp}};
            const auto patterns = jw::find_patterns(level, depth);
            const auto* singleton = pattern_with_target(patterns, yellow);
            QVERIFY(singleton);
            QVERIFY(!jw::matching_example(*singleton, centered_and_clipped, depth - 1));
            const auto* example = jw::matching_example(*singleton, centered_and_clipped, depth);
            QVERIFY(example);
            auto replay = level.initial_configuration;
            int clipped_moves = 0;
            for (const auto& move : example->moves) {
                const auto& used = level.stamps.at(move.stamp);
                QCOMPARE(move.clipped, jw::place_stamp(move.center, used).clipped);
                if (move.clipped) ++clipped_moves;
                jw::apply_stamp(move.center, replay, used);
            }
            QVERIFY(clipped_moves > 0);
            QVERIFY(replay == yellow && example->target == replay);
        };
        check({{{1, 0}, color_1}}, 2);              // One completely clipped placement.
        check({{{0, 0}, color_1}, {{1, 0}, color_1}}, 3); // Two clipped placements cancel.
    }

    void classifies_connected_colored_shapes_and_both_center_coordinates() {
        // Reflection through the three tiles fixes their different colors. Rotation swaps the ends.
        const jw::hex_grid line{{{-1, 0}, color_1}, {{0, 0}, color_2}, {{1, 0}, color_3}};
        const jw::hex_grid turned{{{0, -1}, color_1}, {{0, 0}, color_2}, {{0, 1}, color_3}};
        const auto patterns = jw::find_patterns({{}, {}, {line, turned}}, 1);
        int full_lines = 0;
        for (const auto& pattern : patterns) {
            const auto* centered = jw::matching_example(pattern, {true, false, true, false});
            if (!centered || centered->target.size() != 3) continue;
            ++full_lines;
            QVERIFY(pattern.mirrored && !pattern.rotational);
            QVERIFY(centered->target == line || centered->target == turned);
        }
        QCOMPARE(full_lines, 1);

        // This ring repeats after a half turn. Reflecting it reverses the
        // color order, and both versions share one rotation-only entry.
        jw::hex_grid ring, reflection;
        constexpr std::array colors{color_1, color_2, color_3};
        std::size_t i = 0;
        for (auto cell : jw::neighbors({0, 0}, false)) {
            ring.emplace(cell, colors[i]);
            reflection.emplace(jw::hex_coords{cell.r, cell.q}, colors[i]);
            i = (i + 1) % colors.size();
        }
        const auto rings = jw::find_patterns({{}, {}, {ring, reflection}}, 1);
        int complete_rings = 0;
        for (const auto& group : rings) {
            if (group.examples.front().target.size() == 6) {
                ++complete_rings;
                QVERIFY(group.rotational && !group.mirrored);
            }
        }
        QCOMPARE(complete_rings, 1);

        const jw::hex_grid triangle{{{0, 0}, color_1}, {{1, 0}, color_2}, {{0, 1}, color_3}};
        const jw::hex_grid disconnected{{{-1, 0}, color_1}, {{1, 0}, color_1}};
        for (const auto& stamp : {triangle, disconnected}) {
            for (const auto& group : jw::find_patterns({{}, {}, {stamp}}, 1))
                for (const auto& example : group.examples)
                    QVERIFY(example.target.size() < stamp.size());
        }

        // An adjacent pair can sum to zero on one axis, never on both.
        const jw::hex_grid yellow{{{0, 0}, color_2}};
        for (jw::hex_coords fixed : {jw::hex_coords{0, 1}, {1, 0}}) {
            const auto pairs = jw::find_patterns({{{fixed, color_1}}, {}, {yellow}}, 1);
            bool found_pair = false;
            for (const auto& group : pairs) {
                const auto* example = jw::matching_example(group, {});
                QVERIFY(example);
                if (example->target.size() != 2) continue;
                found_pair = true;
                QVERIFY(!jw::matching_example(group, {true, false, true, true}));
            }
            QVERIFY(found_pair);
        }
    }

    void interrupted_search_retains_reachable_witness() {
        const jw::hex_grid red{{{0, 0}, color_1}}, yellow{{{0, 0}, color_2}}, green{{{0, 0}, color_3}};
        const jw::flipper_level level{{}, {{{1, -2}, color_3}, {{-1, 1}, color_2}}, {red, yellow, green}};
        std::stop_source stop;
        const auto result = jw::analyze_level(level, stop.get_token(),
            [&](const jw::level_analysis&) { stop.request_stop(); });
        QVERIFY(result.overall.status == jw::search_status::unfinished);
        auto board = level.initial_configuration;
        for (const auto& move : result.overall.moves)
            jw::apply_stamp(move.center, board, level.stamps.at(move.stamp));
        QVERIFY(board == level.target);
        const auto cancelled = jw::analyze_level(level, stop.get_token());
        QVERIFY(cancelled.overall.status == jw::search_status::unfinished);
        QVERIFY(cancelled.overall.moves.empty());
    }

    void pattern_browser_offers_depths_up_to_the_level_limit() {
        jw::main_window window({jw::flipper_level{}, {{}, {}, {}, 2}, {{}, {}, {}, 0}});
        window.show();
        QTest::keyClick(&window, Qt::Key_E);
        auto* browse = window.findChild<QPushButton*>("findPatterns");
        auto* number = window.findChild<QSpinBox*>("levelNumber");
        QVERIFY(browse && number);
        for (int maximum : {12, 2, 0}) {
            browse->click();
            QPointer<QDialog> dialog = window.findChild<QDialog*>("patternGallery");
            QVERIFY(dialog && dialog->isVisible());
            auto* depth = dialog->findChild<QComboBox*>("patternDepth");
            auto* use = dialog->findChild<QPushButton*>("usePattern");
            QVERIFY(depth && use);
            QCOMPARE(depth->currentData().toInt(), std::min(3, maximum));
            QCOMPARE(depth->count(), std::max(1, maximum));
            for (int i = 0; i < depth->count(); ++i)
                QCOMPARE(depth->itemData(i).toInt(), maximum == 0 ? 0 : i + 1);
            if (maximum == 0) {
                QVERIFY(!use->isEnabled());
                QVERIFY(!depth->isEnabled());
            }
            dialog->reject();
            QTRY_VERIFY(dialog.isNull());
            number->stepUp();
        }
    }

    void keeps_the_selected_shape_when_its_placement_changes() {
        const jw::hex_grid pink{{{0, 0}, color_1}}, yellow{{{0, 0}, color_2}};
        jw::main_window window({jw::flipper_level{{}, {}, {pink, yellow}}});
        window.show();
        QTest::keyClick(&window, Qt::Key_E);
        auto* browse = window.findChild<QPushButton*>("findPatterns");
        QVERIFY(browse);
        browse->click();
        QPointer<QDialog> dialog = window.findChild<QDialog*>("patternGallery");
        QVERIFY(dialog);
        auto* gallery = dialog->findChild<QListWidget*>();
        auto* depth = dialog->findChild<QComboBox*>("patternDepth");
        auto* moves = dialog->findChild<QLabel*>("patternMoves");
        auto* status = dialog->findChild<QLabel*>("patternStatus");
        auto* middle = filter_box(*dialog, "Centered on board");
        auto* off_center = filter_box(*dialog, "Off-center");
        QLabel* preview = nullptr;
        for (auto* label : dialog->findChildren<QLabel*>())
            if (label->accessibleName() == "Target placement on the board") preview = label;
        QVERIFY(gallery && depth && moves && status && middle && off_center && preview);
        depth->setCurrentIndex(depth->findData(1));
        off_center->setChecked(false);
        QTRY_COMPARE(gallery->count(), 2);
        gallery->setCurrentRow(1);
        const auto selected = gallery->currentItem()->data(Qt::UserRole);
        QVERIFY(selected.isValid());
        const auto center_move = moves->text();
        QVERIFY(center_move.endsWith(" at (0, 0)"));
        const auto center_image = preview->pixmap().toImage();
        QVERIFY(!center_image.isNull());

        off_center->setChecked(true);
        middle->setChecked(false);
        QCOMPARE(gallery->count(), 2);
        QVERIFY(gallery->currentItem());
        QCOMPARE(gallery->currentItem()->data(Qt::UserRole), selected);
        QCOMPARE(moves->text().section(" at ", 0, 0), center_move.section(" at ", 0, 0));
        QVERIFY(moves->text() != center_move);
        const auto shifted = preview->pixmap().toImage();
        QVERIFY(!shifted.isNull() && shifted != center_image);

        // Queue several searches before the event loop can deliver any of their snapshots.
        for (int limit : {12, 2, 12, 1}) depth->setCurrentIndex(depth->findData(limit));
        QTRY_VERIFY(status->text().contains("reachable within 1 move"));
        QCOMPARE(gallery->count(), 2);
        for (int row = 0; row < gallery->count(); ++row) {
            gallery->setCurrentRow(row);
            QVERIFY(!moves->text().contains('\n'));
        }
        depth->setCurrentIndex(depth->findData(12));
        dialog->reject();
        QTRY_VERIFY(dialog.isNull());
    }

    void uses_the_target_reached_by_the_displayed_off_center_clipped_moves() {
        const jw::hex_grid terrain{{{1, -4}, jw::tile::hole}, {{2, -4}, jw::tile::wall}};
        auto yellow = terrain;
        yellow[{0, 1}] = color_2;
        auto initial = yellow;
        initial[{-4, 0}] = initial[{4, 0}] = color_1;
        auto original_target = terrain;
        original_target[{1, -1}] = color_3;
        const jw::hex_grid left{{{0, 0}, color_1}, {{-1, 0}, color_1}}, right{{{0, 0}, color_1}, {{1, 0}, color_1}};
        const std::vector<jw::hex_grid> stamps{left, right};
        jw::main_window window({jw::flipper_level{initial, original_target, stamps, 2}});
        window.show();
        QTest::keyClick(&window, Qt::Key_E);
        auto* browse = window.findChild<QPushButton*>("findPatterns");
        auto* path = window.findChild<QLineEdit*>("levelPath");
        auto* save = window.findChild<QPushButton*>("saveLevels");
        QVERIFY(browse && path && save);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        path->setText(dir.filePath("patterns.json"));
        for (bool apply : {false, true}) {
            browse->click();
            QPointer<jw::pattern_gallery> dialog =
                dynamic_cast<jw::pattern_gallery*>(window.findChild<QDialog*>("patternGallery"));
            QVERIFY(dialog);
            auto* gallery = dialog->findChild<QListWidget*>();
            auto* depth = dialog->findChild<QComboBox*>("patternDepth");
            auto* moves = dialog->findChild<QLabel*>("patternMoves");
            auto* status = dialog->findChild<QLabel*>("patternStatus");
            auto* use = dialog->findChild<QPushButton*>("usePattern");
            auto* middle = filter_box(*dialog, "Centered on board");
            auto* off_center = filter_box(*dialog, "Off-center");
            auto* free = filter_box(*dialog, "Without edge effects");
            auto* clipped = filter_box(*dialog, "With edge effects");
            QVERIFY(gallery && depth && moves && status && use && middle && off_center && free && clipped);
            QVERIFY(middle->isChecked() && off_center->isChecked() && free->isChecked() && clipped->isChecked());
            QTRY_VERIFY(use->isEnabled());
            middle->setChecked(false);
            free->setChecked(false);
            QCOMPARE(gallery->count(), 1);
            off_center->setChecked(false);
            QCOMPARE(gallery->count(), 0);
            QVERIFY(!use->isEnabled() && moves->text().isEmpty());
            QVERIFY(status->text().contains("placement", Qt::CaseInsensitive));
            off_center->setChecked(true);
            clipped->setChecked(false);
            QCOMPARE(gallery->count(), 0);
            QVERIFY(!use->isEnabled());
            QVERIFY(status->text().contains("stamp moves", Qt::CaseInsensitive));
            clipped->setChecked(true);

            depth->setCurrentIndex(depth->findData(1));
            QTRY_COMPARE(gallery->count(), 0);
            QVERIFY(!use->isEnabled());
            depth->setCurrentIndex(depth->findData(2));
            QTRY_COMPARE(gallery->count(), 1);
            QVERIFY(use->isEnabled());
            const auto lines = moves->text().split('\n');
            QCOMPARE(lines.size(), 2);
            auto replay = initial;
            const QRegularExpression format(R"(^(\d+)\. Stamp (\d+) at \((-?\d+), (-?\d+)\) \(clipped\)$)");
            for (int i = 0; i < lines.size(); ++i) {
                const auto match = format.match(QString(lines[i]).replace(QChar(0x2212), '-'));
                QVERIFY2(match.hasMatch(), qPrintable(lines[i]));
                QCOMPARE(match.captured(1).toInt(), i + 1);
                const int stamp = match.captured(2).toInt() - 1;
                QVERIFY(stamp >= 0 && stamp < static_cast<int>(stamps.size()));
                const jw::hex_coords at{match.captured(3).toInt(), match.captured(4).toInt()};
                QVERIFY(jw::board_cells().contains(at));
                QVERIFY(jw::place_stamp(at, stamps[stamp], replay).clipped);
                QVERIFY(jw::apply_stamp(at, replay, stamps[stamp]));
            }
            QVERIFY(replay == yellow);
            QVERIFY(dialog->selected_target() == replay);
            if (apply) use->click();
            else dialog->reject();
            QTRY_VERIFY(dialog.isNull());
            save->click();
            const auto saved = jw::from_json(path->text().toStdString());
            QCOMPARE(saved.size(), 1u);
            QVERIFY(saved.front().target == (apply ? replay : original_target));
            QVERIFY(saved.front().initial_configuration == initial);
            QVERIFY(saved.front().stamps == stamps);
            QCOMPARE(saved.front().max_moves.value_or(-1), 2);
        }
    }

    void inspects_unsaved_target_and_copies_its_stamp_center() {
        const jw::hex_grid pink{{{0, 0}, color_1}};
        jw::main_window window({jw::flipper_level{{}, {}, {{}, pink}}});
        window.show();
        QTest::keyClick(&window, Qt::Key_E);
        auto* board = window.findChild<jw::game_board*>();
        auto* analyze = window.findChild<QPushButton*>("analyzeLevel");
        auto* coords = window.findChild<QLabel*>("hoverCoordinates");
        auto* status = window.findChild<QLabel*>("analysisStatus");
        auto* show = window.findChild<QPushButton*>("showMoves");
        auto* copy = window.findChild<QPushButton*>("copyMoves");
        QVERIFY(board && analyze && coords && status && show && copy);
        const QPoint target_hex{115, 64}, board_hex{538, 243};
        const QString axial = QStringLiteral("(1, \u22122)");
        QTest::mouseMove(board, board_hex);
        QCOMPARE(coords->text(), axial);
        click(*board, target_hex);
        QCOMPARE(coords->text(), axial);
        QEvent leave(QEvent::Leave);
        QApplication::sendEvent(board, &leave);
        QVERIFY(coords->text().isEmpty());
        QTest::mouseMove(board, first_stamp);
        QVERIFY(coords->text().isEmpty());
        analyze->click();
        QTRY_VERIFY(show->isEnabled());
        QVERIFY(status->text().contains("Minimum 1 move"));
        auto* second = board->findChild<QLabel*>("stampLabel2");
        QVERIFY(second && second->isVisible());
        QCOMPARE(second->text(), QString("Stamp 2"));
        const auto before = board->grab().toImage();
        QSignalSpy edits(board, &jw::game_board::level_edited);
        show->click();
        auto* moves = visible_moves_window();
        QVERIFY(moves && moves->isReadOnly());
        QCOMPARE(moves->windowType(), Qt::Window);
        QCOMPARE(moves->windowModality(), Qt::NonModal);
        moves->selectAll();
        moves->copy();
        const auto line = "1. Stamp 2 at " + axial;
        QCOMPARE(QApplication::clipboard()->text(), line);
        copy->click();
        QCOMPARE(moves->toPlainText(), line);
        QCOMPARE(QApplication::clipboard()->text(), line);
        QCOMPARE(board->grab().toImage(), before);
        QCOMPARE(edits.count(), 0);
        QTest::keyClick(&window, Qt::Key_E);
        QVERIFY(moves->isVisible() && !show->isVisible());
        QSignalSpy solved(board, &jw::game_board::solved);
        click(*board, {1167, 360});
        click(*board, board_hex);
        QCOMPARE(solved.count(), 1);
        QCOMPARE(moves->toPlainText(), line);
        QTest::keyClick(&window, Qt::Key_E);
        window.findChild<QPushButton*>("removeStamp")->click();
        QVERIFY(!board->findChild<QLabel*>("stampLabel2"));
        QVERIFY(!copy->isEnabled() && !show->isEnabled());
        QVERIFY(status->text().isEmpty());
        QCOMPARE(board->grab().toImage().copy(QRect(board_hex, QSize(45, 40))),
                 before.copy(QRect(board_hex, QSize(45, 40))));
        // Invalidate the snapshot before its queued completion can run.
        analyze->click();
        click(*board, target_hex);
        QTest::qWait(100);
        QVERIFY(status->text().isEmpty());
    }

    void switches_and_copies_both_shortest_solutions() {
        const jw::hex_grid pair{{{0, 0}, color_1}, {{1, 0}, color_1}};
        const jw::hex_grid yellow{{{0, 0}, color_2}}, green{{{0, 0}, color_3}};
        const jw::hex_grid boundary{{{4, 0}, color_1}};
        jw::main_window window({{{}, boundary, {pair, yellow, green}},
                                {{}, boundary, {pair}}, {{}, boundary, {}}, {}});
        window.show();
        QTest::keyClick(&window, Qt::Key_E);
        auto* analyze = window.findChild<QPushButton*>("analyzeLevel");
        auto* status = window.findChild<QLabel*>("analysisStatus");
        auto* variant = window.findChild<QComboBox*>("solutionVariant");
        auto* copy = window.findChild<QPushButton*>("copyMoves");
        auto* show = window.findChild<QPushButton*>("showMoves");
        auto* level = window.findChild<QSpinBox*>("levelNumber");
        QVERIFY(analyze && status && variant && copy && show && level);
        analyze->click();
        QTRY_COMPARE(status->text(), QStringLiteral("Minimum 1 move \u00b7 2 without edge effects"));
        QVERIFY(variant->isVisible());
        show->click();
        auto* moves = visible_moves_window();
        QVERIFY(moves);
        copy->click();
        const QString clipped = "1. Stamp 1 at (4, 0) (clipped)";
        QCOMPARE(QApplication::clipboard()->text(), clipped);
        QCOMPARE(moves->toPlainText(), clipped);
        variant->setCurrentIndex(1);
        copy->click();
        const auto lines = QApplication::clipboard()->text().split('\n');
        QCOMPARE(lines.size(), 2);
        QCOMPARE(moves->toPlainText(), clipped);
        moves->close();
        QVERIFY(!moves->isVisible());
        show->click();
        QVERIFY(moves->isVisible());
        QCOMPARE(moves->toPlainText(), lines.join('\n'));
        QStringList stamps;
        for (int i = 0; i < 2; ++i) {
            QVERIFY(lines[i].startsWith(QString::number(i + 1) + ". "));
            QVERIFY(lines[i].endsWith(" at (4, 0)"));
            stamps << lines[i].section(' ', 1, 2);
        }
        stamps.sort();
        QCOMPARE(stamps, QStringList({"Stamp 2", "Stamp 3"}));
        level->setValue(2);
        QVERIFY(moves->isVisible() && !variant->isVisible());
        QCOMPARE(moves->toPlainText(), lines.join('\n'));
        QVERIFY(!window.findChild<QLabel*>("stampLabel2"));
        analyze->click();
        QTRY_COMPARE(status->text(), QStringLiteral("Minimum 1 move \u00b7 Edge effects required"));
        level->setValue(3);
        analyze->click();
        QTRY_COMPARE(status->text(), QString("Unsolvable"));
        QVERIFY(!copy->isEnabled());
        level->setValue(4);
        analyze->click();
        QTRY_COMPARE(status->text(), QString("Already solved in 0 moves"));
    }

    void picks_the_visible_wall_top_and_the_exposed_hole_in_the_editor() {
        const jw::hex_grid terrain{{{0, 0}, jw::tile::wall}, {{0, -1}, jw::tile::hole}};
        jw::game_board board;
        board.resize(jw::k_board_wd, jw::k_board_hgt);
        board.show();
        QSignalSpy coordinates(&board, &jw::game_board::coordinates_changed);
        jw::flipper_level edited;
        connect(&board, &jw::game_board::level_edited, this,
                [&](const jw::flipper_level& level) { edited = level; });
        for (const auto& position : {QPoint{100, 79}, QPoint{100, 73}}) {
            const bool on_wall = position.y() == 79;
            board.set({terrain, terrain, {}}, false, jw::board_mode::edit);
            QTest::mouseMove(&board, position);
            QCOMPARE(coordinates.last().front().toString(),
                     on_wall ? QString("(0, 0)") : QStringLiteral("(0, \u22121)"));
            click(board, position);
            auto expected = terrain;
            if (on_wall) expected.erase(jw::hex_coords{0, 0});
            else expected[{0, -1}] = jw::tile::wall;
            QVERIFY(edited.initial_configuration == expected);
            QVERIFY(edited.target == expected);
        }
    }

    void stamps_and_previews_at_the_raised_wall_top() {
        const jw::hex_grid terrain{{{0, 0}, jw::tile::wall}, {{0, -1}, jw::tile::hole}};
        const jw::hex_grid stamp{{{0, 0}, jw::tile::hole}, {{0, 1}, color_1}};
        auto target = terrain;
        target[{0, 1}] = color_1;
        jw::game_board board;
        board.resize(jw::k_board_wd, jw::k_board_hgt);
        board.set({terrain, target, {stamp}});
        board.show();
        click(board, first_stamp);
        QTest::mouseMove(&board, center);
        const auto at_center = board.grab().toImage();
        const QPoint wall_top{470, 319};
        QTest::mouseMove(&board, wall_top);
        QCOMPARE(board.grab().toImage(), at_center);
        QSignalSpy solved(&board, &jw::game_board::solved);
        click(board, wall_top);
        QCOMPARE(solved.count(), 1);
    }

    void edits_shared_board_terrain_and_independent_stamp_holes() {
        const jw::hex_grid_viewport board{{0, 0}, 10, false}, target{{200, 0}, 10, false},
                                    stamp{{400, 0}, 10, false};
        const jw::hex_coords cell{0, 0};
        jw::flipper_level level{{{cell, color_3}}, {{cell, color_2}}, {{{cell, color_3}}}};
        auto click_cell = [&](const auto& view) {
            return jw::edit_cell_at(level, view.origin, board, target, {stamp});
        };
        QVERIFY(click_cell(board));
        QCOMPARE(jw::tile_at(level.initial_configuration, cell), jw::tile::hole);
        QCOMPARE(jw::tile_at(level.target, cell), jw::tile::hole);
        QVERIFY(click_cell(target));
        QCOMPARE(jw::tile_at(level.initial_configuration, cell), jw::tile::wall);
        QCOMPARE(jw::tile_at(level.target, cell), jw::tile::wall);
        QVERIFY(click_cell(stamp));
        QCOMPARE(jw::tile_at(level.stamps[0], cell), jw::tile::hole);
        QVERIFY(click_cell(board));
        QVERIFY(level.initial_configuration.empty() && level.target.empty());
        QVERIFY(click_cell(target));
        QVERIFY(level.initial_configuration.empty());
        QCOMPARE(jw::tile_at(level.target, cell), color_1);
        QVERIFY(click_cell(stamp));
        QVERIFY(level.stamps[0].empty());
    }

    void reads_shared_terrain_from_either_side_and_round_trips_stamp_holes() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile file(dir.filePath("terrain.json"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"([{"initial_configuration":[{"q":0,"r":0,"terrain":"hole"}],
                         "target":[{"q":1,"r":0,"terrain":"wall"},{"q":2,"r":0,"color":0}],
                         "stamps":[[{"q":0,"r":0,"terrain":"hole"},{"q":1,"r":0,"color":2}]]}])");
        file.close();
        const auto path = file.fileName().toStdString();
        const jw::hex_grid terrain{{{0, 0}, jw::tile::hole}, {{1, 0}, jw::tile::wall}};
        auto target = terrain;
        target[{2, 0}] = color_1;
        const jw::hex_grid stamp{{{0, 0}, jw::tile::hole}, {{1, 0}, color_3}};
        for (int pass = 0; pass < 2; ++pass) {
            const auto levels = jw::from_json(path);
            QCOMPARE(levels.size(), 1u);
            QVERIFY(levels[0].initial_configuration == terrain);
            QVERIFY(levels[0].target == target);
            QVERIFY(levels[0].stamps == std::vector<jw::hex_grid>{stamp});
            if (pass == 0) jw::to_json(levels, path);
        }
    }

    void saves_one_sided_terrain_over_an_explicit_empty_tile() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = dir.filePath("sparse.json").toStdString();
        const jw::hex_coords cell{1, -1};
        const jw::hex_grid terrain{{cell, jw::tile::hole}};
        const jw::hex_grid blank{{cell, jw::tile::empty}};
        jw::to_json({{terrain, blank, {}}, {blank, terrain, {}}}, path);
        const auto levels = jw::from_json(path);
        QCOMPARE(levels.size(), 2u);
        for (const auto& level : levels) {
            QVERIFY(level.initial_configuration == terrain);
            QVERIFY(level.target == terrain);
        }
    }

    void rejects_invalid_terrain_on_load_and_save() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile file(dir.filePath("terrain.json"));
        const auto path = file.fileName().toStdString();
        const QByteArray hole = R"({"q":0,"r":0,"terrain":"hole"})";
        const QByteArray wall = R"({"q":0,"r":0,"terrain":"wall"})";
        const QByteArray color = R"({"q":0,"r":0,"color":1})";
        auto check_invalid = [&](QByteArray initial, QByteArray target, QByteArray stamp) {
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("[{\"initial_configuration\":[" + initial + "],\"target\":[" + target +
                       "],\"stamps\":[[" + stamp + "]]}]");
            file.close();
            QVERIFY_THROWS_EXCEPTION(std::runtime_error, jw::from_json(path));
        };
        check_invalid(R"({"q":0,"r":0,"terrain":"sand"})", {}, {});
        check_invalid(R"({"q":0,"r":0,"color":1,"terrain":"hole"})", {}, {});
        check_invalid(hole, wall, {});
        check_invalid(color, hole, {});
        check_invalid({}, {}, wall);

        jw::flipper_level level{{}, {}, {{{{0, 0}, jw::tile::wall}}}};
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, jw::to_json({level}, path));
        level.stamps.clear();
        level.initial_configuration[{0, 0}] = jw::tile::wall;
        level.target[{0, 0}] = color_1;
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, jw::to_json({level}, path));
    }

    void edits_all_grids_and_keeps_playtest_moves_out_of_json() {
        const jw::hex_grid pink{{{0, 0}, color_1}};
        jw::main_window window({jw::flipper_level{{}, {}, {{}}}});
        window.show();
        QTest::keyClick(&window, Qt::Key_E);
        auto* path = window.findChild<QLineEdit*>("levelPath");
        auto* save = window.findChild<QPushButton*>("saveLevels");
        auto* play = window.findChild<QPushButton*>("playLevel");
        auto* limit = window.findChild<QSpinBox*>("maxMoves");
        auto* board = window.findChild<jw::game_board*>();
        QVERIFY(path && path->isVisible() && save && play && board && limit);
        QCOMPARE(limit->text(), QString("Unlimited"));
        limit->setValue(2);
        QVERIFY(path->mapTo(&window, QPoint()).y() >= board->height());
        QTRY_VERIFY(window.rect().contains(play->mapTo(&window, play->rect().bottomRight())));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        path->setFocus();
        QTest::keyClicks(path, "level.json");
        QCOMPARE(path->text(), QString("level.json"));
        path->setText(dir.filePath("level.json"));
        click(*board, above_center);
        click(*board, first_stamp);
        for (int i = 0; i < 6; ++i) {
            click(*board, center);
        }
        click(*board, {100, 90});
        play->click();
        QVERIFY(!path->isVisible());
        QSignalSpy solved(board, &jw::game_board::solved);
        click(*board, first_stamp);
        click(*board, center);
        click(*board, above_center);
        QCOMPARE(solved.count(), 1);
        QTest::keyClick(board, Qt::Key_E);
        QVERIFY(path->isVisible());
        save->click();
        const auto levels = jw::from_json(path->text().toStdString());
        QCOMPARE(levels.size(), 1u);
        QCOMPARE(levels[0].max_moves.value_or(-1), 2);
        const jw::hex_grid original{{{0, -1}, color_1}};
        QVERIFY(levels[0].initial_configuration == original);
        QVERIFY(levels[0].target == pink);
        QVERIFY(levels[0].stamps == std::vector<jw::hex_grid>{pink});
    }

    void navigates_and_edits_loaded_level_collection() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto file = dir.filePath("levels.json");
        const jw::hex_grid pink{{{0, 0}, color_1}};
        jw::to_json({{}, {{}, pink, {}}}, file.toStdString());
        jw::main_window window(std::vector<jw::flipper_level>{});
        window.show();
        QTest::keyClick(&window, Qt::Key_E);
        auto* path = window.findChild<QLineEdit*>("levelPath");
        auto* load = window.findChild<QPushButton*>("loadLevels");
        auto* save = window.findChild<QPushButton*>("saveLevels");
        auto* number = window.findChild<QSpinBox*>("levelNumber");
        auto* add = window.findChild<QPushButton*>("addLevel");
        auto* remove = window.findChild<QPushButton*>("deleteLevel");
        auto* add_stamp = window.findChild<QPushButton*>("addStamp");
        auto* remove_stamp = window.findChild<QPushButton*>("removeStamp");
        QVERIFY(path && load && save && number && add && remove && add_stamp && remove_stamp);
        path->setText(file);
        load->click();
        QCOMPARE(number->maximum(), 2);
        number->setValue(2);
        number->setFocus();
        QTest::keyClick(number, Qt::Key_E);
        QVERIFY(!path->isVisible());
        QTest::keyClick(&window, Qt::Key_E);
        QVERIFY(path->isVisible());
        QVERIFY(!remove_stamp->isEnabled());
        add_stamp->click();
        click(*window.findChild<jw::game_board*>(), first_stamp);
        add_stamp->click();
        remove_stamp->click();
        click(*window.findChild<jw::game_board*>(), center);
        add->click();
        QCOMPARE(number->value(), 3);
        number->setValue(1);
        remove->click();
        path->setText(dir.filePath("missing.json"));
        load->click();
        QCOMPARE(number->maximum(), 2);
        path->setText(file);
        save->click();
        const auto saved = jw::from_json(file.toStdString());
        QCOMPARE(saved.size(), 2u);
        QVERIFY(saved.front().initial_configuration == pink);
        QVERIFY(saved.front().target == pink);
        QVERIFY(saved.front().stamps == std::vector<jw::hex_grid>{pink});
        remove->click();
        remove->click();
        QVERIFY(!remove->isEnabled());
        save->click();
        QVERIFY(jw::from_json(file.toStdString()).empty());
        add->click();
        QVERIFY(remove->isEnabled());
        QCOMPARE(number->value(), 1);
    }

    void emits_solved_on_exact_match() {
        jw::game_board board;
        board.resize(jw::k_board_wd, jw::k_board_hgt);
        board.show();
        QSignalSpy solved(&board, &jw::game_board::solved);
        QSignalSpy advance(&board, &jw::game_board::advance_requested);
        QVERIFY(solved.isValid());

        // An extra pink tile must be cleared even after the center matches.
        const jw::flipper_level level{
            {{{0, -1}, color_1}}, {{{0, 0}, color_1}}, {jw::hex_grid{{{0, 0}, color_1}}}
        };
        board.set(level, true);
        click(board, first_stamp);
        click(board, center);
        QCOMPARE(solved.count(), 0);
        click(board, above_center);
        QCOMPARE(solved.count(), 1);
        QCOMPARE(advance.count(), 0);
        const auto finished = board.grab().toImage();
        click(board, center);
        QCOMPARE(advance.count(), 1);
        QCOMPARE(solved.count(), 1);
        QCOMPARE(board.grab().toImage(), finished);

        board.set(level, true);
        click(board, first_stamp);
        click(board, center);
        click(board, above_center);
        QCOMPARE(solved.count(), 2);
        QCOMPARE(advance.count(), 1);
    }

    void slides_to_the_next_level_and_stops_at_the_last() {
        const jw::hex_grid pink_center{{{0, 0}, color_1}};
        const jw::flipper_level first{{}, pink_center, {pink_center}};
        const jw::flipper_level second{{}, {{{0, -1}, color_1}}, {pink_center}};
        jw::main_window window({first, second});
        window.show();
        QPointer<jw::game_board> outgoing = window.findChild<jw::game_board*>();
        QVERIFY(outgoing);
        click(*outgoing, first_stamp);
        click(*outgoing, center);

        QCOMPARE(window.findChildren<jw::game_board*>().size(), 1);
        auto* message = outgoing->findChild<QLabel*>();
        QVERIFY(message && message->isVisible());
        QVERIFY(message->text().contains("Click"));
        const auto solved_board = outgoing->grab().toImage();
        QTest::mouseMove(outgoing, first_stamp);
        QCOMPARE(outgoing->grab().toImage(), solved_board);
        click(*outgoing, message->geometry().center());

        auto boards = window.findChildren<jw::game_board*>();
        QCOMPARE(boards.size(), 2);
        boards.removeOne(outgoing);
        auto* incoming = boards.front();
        QCOMPARE(incoming->x(), outgoing->x() + outgoing->width());
        QVERIFY(incoming->isVisible());
        QVERIFY(!outgoing->isEnabled() && !incoming->isEnabled());
        QTRY_VERIFY(outgoing.isNull());
        QCOMPARE(incoming->pos(), QPoint(0, 0));
        QVERIFY(incoming->isEnabled());

        QSignalSpy solved(incoming, &jw::game_board::solved);
        click(*incoming, first_stamp);
        click(*incoming, above_center);
        QCOMPARE(solved.count(), 1);
        auto* final_message = incoming->findChild<QLabel*>();
        QVERIFY(final_message && final_message->isVisible());
        QVERIFY(!final_message->text().contains("Click"));
        const auto final_board = incoming->grab().toImage();
        click(*incoming, first_stamp);
        click(*incoming, above_center);
        QCOMPARE(incoming->grab().toImage(), final_board);
        QCOMPARE(solved.count(), 1);
        QCOMPARE(window.findChildren<jw::game_board*>().size(), 1);
    }
};

QTEST_MAIN(level_tests)
#include "level_tests.moc"
