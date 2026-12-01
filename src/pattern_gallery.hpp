#pragma once

#include "pattern_search.hpp"
#include <QDialog>
#include <map>
#include <optional>

class QCheckBox;
class QLabel;
class QComboBox;
class QListWidget;
class QPushButton;

namespace jw {
    class pattern_gallery : public QDialog {
    public:
        explicit pattern_gallery(QWidget* parent);
        ~pattern_gallery() override;
        void start(flipper_level level);
        const hex_grid& selected_target() const;

    private:
        void search_depth();
        void receive(std::vector<found_pattern> patterns);
        void refilter();
        void update_status();
        void select(int row);
        pattern_filters filters() const;

        flipper_level level_;
        QComboBox* depth_;
        QCheckBox* centered_;
        QCheckBox* off_center_;
        QCheckBox* edge_free_;
        QCheckBox* clipped_;
        QLabel* status_;
        QListWidget* gallery_;
        QLabel* preview_;
        QLabel* moves_;
        QPushButton* use_;
        std::stop_source stop_;
        bool searching_ = false;
        std::map<unsigned, found_pattern> results_;
        struct visible_pattern {
            unsigned key;
            pattern_example example;
        };
        std::vector<visible_pattern> visible_;
        std::optional<unsigned> selected_key_;
    };
}
