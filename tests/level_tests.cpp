#include "main_window.hpp"
#include <QLabel>
#include <QPointer>
#include <QSignalSpy>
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
