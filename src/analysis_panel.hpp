#pragma once

#include "level_solver.hpp"
#include <QWidget>
#include <QFutureWatcher>
#include <QPlainTextEdit>

class QComboBox;
class QLabel;
class QPushButton;

namespace jw {
    class analysis_panel : public QWidget {
        Q_OBJECT
    public:
        explicit analysis_panel(QWidget* parent);
        ~analysis_panel() override;
        void start(flipper_level level);
        void clear(bool has_level);
        void set_coordinates(const QString& text);

    signals:
        void analyze_requested();
        void patterns_requested();

    private:
        void display(level_analysis result, bool finished);
        void update_move_actions();
        QString selected_moves_text() const;
        const solution& selected_solution() const;

        QPushButton* analyze_;
        QPushButton* patterns_;
        QPushButton* show_;
        QPushButton* copy_;
        QLabel* status_;
        QLabel* coordinates_;
        QComboBox* variant_;
        QPlainTextEdit moves_window_;
        QFutureWatcher<level_analysis>* worker_ = nullptr;
        std::stop_source stop_;
        level_analysis result_;
    };
}
