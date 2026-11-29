#include "main_window.hpp"
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTest>

namespace {
    const QPoint first_stamp{942, 360};
    const QPoint center{470, 360};
    const QPoint above_center{470, 282};

    void click(jw::game_board& board, QPoint position) {
        QTest::mouseMove(&board, position);
        QTest::mouseClick(&board, Qt::LeftButton, Qt::NoModifier, position);
    }
}

class level_tests : public QObject {
    Q_OBJECT

private slots:
    void edits_all_grids_and_keeps_playtest_moves_out_of_json() {
        const jw::hex_grid pink{{{0, 0}, 0}};
        jw::main_window window({jw::flipper_level{{}, {}, {{}}}});
        window.show();
        QTest::keyClick(&window, Qt::Key_E);
        auto* path = window.findChild<QLineEdit*>("levelPath");
        auto* save = window.findChild<QPushButton*>("saveLevels");
        auto* play = window.findChild<QPushButton*>("playLevel");
        auto* board = window.findChild<jw::game_board*>();
        QVERIFY(path && path->isVisible() && save && play && board);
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
        click(*board, {100, 90});
        for (int i = 0; i < 4; ++i) {
            click(*board, center);
        }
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
        const jw::hex_grid original{{{0, -1}, 0}};
        QVERIFY(levels[0].initial_configuration == original);
        QVERIFY(levels[0].target == pink);
        QVERIFY(levels[0].stamps == std::vector<jw::hex_grid>{pink});
    }

    void navigates_and_edits_loaded_level_collection() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto file = dir.filePath("levels.json");
        const jw::hex_grid pink{{{0, 0}, 0}};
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
            {{{0, -1}, 0}}, {{{0, 0}, 0}}, {jw::hex_grid{{{0, 0}, 0}}}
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
        const jw::hex_grid pink_center{{{0, 0}, 0}};
        const jw::flipper_level first{{}, pink_center, {pink_center}};
        const jw::flipper_level second{{}, {{{0, -1}, 0}}, {pink_center}};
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
