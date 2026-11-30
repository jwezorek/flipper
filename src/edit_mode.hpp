#pragma once

#include "flipper.hpp"
#include <QWidget>

class QPushButton;
class QSpinBox;

namespace jw {
    class analysis_panel;

    bool edit_cell_at(flipper_level& level, point position, const hex_grid_viewport& board,
                      const hex_grid_viewport& target, const std::vector<hex_grid_viewport>& stamps);

    class edit_mode : public QWidget {
        Q_OBJECT

    public:
        edit_mode(std::vector<flipper_level>& levels, std::size_t& level_index,
                  const QString& path, QWidget* parent);
        void refresh_controls();
        analysis_panel* analysis() const { return analysis_; }

    signals:
        void level_changed();
        void toggle_requested();

    protected:
        bool eventFilter(QObject* watched, QEvent* event) override;

    private:
        std::vector<flipper_level>& levels_;
        std::size_t& level_index_;
        QSpinBox* level_number_;
        QSpinBox* max_moves_;
        QPushButton* delete_level_;
        QPushButton* add_stamp_;
        QPushButton* remove_stamp_;
        QPushButton* play_;
        analysis_panel* analysis_;
    };

}
