#pragma once

#include "level_solver.hpp"
#include <QWidget>
#include <QFutureWatcher>

class QComboBox;
class QDialog;
class QLabel;
class QListWidget;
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
        void preview_changed(std::optional<solution_move> move);

    private:
        void display(level_analysis result, bool finished);
        void refresh_moves();
        const solution& selected_solution() const;

        QPushButton* analyze_;
        QPushButton* show_;
        QPushButton* copy_;
        QLabel* status_;
        QLabel* coordinates_;
        QComboBox* variant_;
        QDialog* inspector_;
        QListWidget* moves_;
        QFutureWatcher<level_analysis>* worker_ = nullptr;
        std::stop_source stop_;
        level_analysis result_;
    };
}
