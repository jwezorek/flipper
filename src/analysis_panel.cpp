#include "analysis_panel.hpp"
#include "move_text.hpp"
#include <QApplication>
#include <QBoxLayout>
#include <QClipboard>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QtConcurrentRun>

namespace {
    using namespace jw;
    QString move_count(std::size_t count) {
        return QStringLiteral("%1 %2").arg(count).arg(count == 1 ? "move" : "moves");
    }

    QString scope_status(const solution& answer) {
        if (answer.status == search_status::unsolvable) return QStringLiteral("unsolvable");
        if (answer.status == search_status::minimum) return "minimum " + move_count(answer.moves.size());
        if (answer.moves.empty()) return QStringLiteral("unfinished");
        return move_count(answer.moves.size()) + " found";
    }

    QString summary(const level_analysis& result, bool finished) {
        const auto& [all, free] = result;
        if (all.status == search_status::unsolvable) return QStringLiteral("Unsolvable");
        if (all.status == search_status::minimum && all.moves.empty())
            return QStringLiteral("Already solved in 0 moves");
        if (all.status == search_status::unfinished || free.status == search_status::unfinished) {
            return QStringLiteral("%1 \u00b7 Overall: %2 \u00b7 Edge-free: %3")
                .arg(finished ? "Search interrupted" : "Searching", scope_status(all), scope_status(free));
        }
        const auto minimum = "Minimum " + move_count(all.moves.size());
        if (free.status == search_status::unsolvable)
            return minimum + QStringLiteral(" \u00b7 Edge effects required");
        if (all.moves.size() == free.moves.size()) return minimum + " without edge effects";
        return minimum + QStringLiteral(" \u00b7 %1 without edge effects").arg(free.moves.size());
    }
}

jw::analysis_panel::analysis_panel(QWidget* parent) : QWidget(parent) {
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    analyze_ = new QPushButton(tr("Analyze level"), this);
    analyze_->setObjectName("analyzeLevel");
    patterns_ = new QPushButton(tr("Find patterns\u2026"), this);
    patterns_->setObjectName("findPatterns");
    status_ = new QLabel(this);
    status_->setObjectName("analysisStatus");
    coordinates_ = new QLabel(this);
    coordinates_->setObjectName("hoverCoordinates");
    variant_ = new QComboBox(this);
    variant_->setObjectName("solutionVariant");
    variant_->addItems({tr("Overall solution"), tr("Edge-free solution")});
    show_ = new QPushButton(tr("Show moves"), this);
    show_->setObjectName("showMoves");
    copy_ = new QPushButton(tr("Copy moves"), this);
    copy_->setObjectName("copyMoves");
    row->addWidget(analyze_);
    row->addWidget(patterns_);
    row->addWidget(status_, 1);
    row->addWidget(variant_);
    row->addWidget(show_);
    row->addWidget(copy_);
    row->addWidget(coordinates_);
    coordinates_->setMinimumWidth(fontMetrics().horizontalAdvance(axial_text({-4, -4})) + 8);

    moves_window_.setObjectName("solutionMoves");
    moves_window_.setWindowTitle(tr("Solution moves"));
    moves_window_.setReadOnly(true);
    moves_window_.setAttribute(Qt::WA_QuitOnClose, false);
    moves_window_.resize(400, 240);
    connect(patterns_, &QPushButton::clicked, this, &analysis_panel::patterns_requested);
    connect(analyze_, &QPushButton::clicked, this, [this] {
        if (worker_) {
            stop_.request_stop();
            analyze_->setEnabled(false);
        } else emit analyze_requested();
    });
    connect(show_, &QPushButton::clicked, this, [this] {
        moves_window_.setPlainText(selected_moves_text());
        if (moves_window_.isMinimized()) moves_window_.showNormal();
        else moves_window_.show();
        moves_window_.raise();
        moves_window_.activateWindow();
    });
    connect(copy_, &QPushButton::clicked, this, [this] {
        QApplication::clipboard()->setText(selected_moves_text());
    });
    clear(false);
}

jw::analysis_panel::~analysis_panel() {
    stop_.request_stop();
}

void jw::analysis_panel::set_coordinates(const QString& text) {
    coordinates_->setText(text);
}

void jw::analysis_panel::clear(bool has_level) {
    stop_.request_stop();
    worker_ = nullptr;
    result_ = {};
    variant_->setCurrentIndex(0);
    variant_->hide();
    update_move_actions();
    status_->clear();
    analyze_->setText(tr("Analyze level"));
    analyze_->setEnabled(has_level);
    patterns_->setEnabled(has_level);
}

void jw::analysis_panel::start(flipper_level level) {
    clear(true);
    stop_ = std::stop_source{};
    auto* watcher = new QFutureWatcher<level_analysis>(this);
    worker_ = watcher;
    analyze_->setText(tr("Cancel search"));
    status_->setText(tr("Checking reachability\u2026"));
    connect(watcher, &QFutureWatcherBase::resultReadyAt, this, [this, watcher](int index) {
        if (worker_ == watcher) display(watcher->resultAt(index), false);
    });
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        if (worker_ == watcher) {
            worker_ = nullptr;
            display(watcher->resultAt(watcher->future().resultCount() - 1), true);
            analyze_->setText(tr("Analyze level"));
            analyze_->setEnabled(true);
        }
        watcher->deleteLater();
    });
    watcher->setFuture(QtConcurrent::run([level = std::move(level), token = stop_.get_token()]
            (QPromise<level_analysis>& promise) {
        const auto result = analyze_level(level, token, [&](const level_analysis& partial) {
            promise.addResult(partial);
        });
        promise.addResult(result);
    }));
}

const jw::solution& jw::analysis_panel::selected_solution() const {
    return variant_->currentIndex() == 1 ? result_.edge_free : result_.overall;
}

void jw::analysis_panel::display(level_analysis result, bool finished) {
    result_ = std::move(result);
    const bool alternatives = !result_.edge_free.moves.empty() &&
        result_.overall.moves != result_.edge_free.moves;
    if (!alternatives) variant_->setCurrentIndex(0);
    variant_->setVisible(alternatives);
    status_->setText(summary(result_, finished));
    update_move_actions();
}

QString jw::analysis_panel::selected_moves_text() const {
    QStringList lines;
    const auto& steps = selected_solution().moves;
    for (std::size_t i = 0; i < steps.size(); ++i) lines << move_text(i, steps[i]);
    return lines.join('\n');
}

void jw::analysis_panel::update_move_actions() {
    const bool has_moves = !selected_solution().moves.empty();
    show_->setEnabled(has_moves);
    copy_->setEnabled(has_moves);
}
