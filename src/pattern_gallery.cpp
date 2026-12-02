#include "pattern_gallery.hpp"
#include "hex_paint.hpp"
#include "move_text.hpp"
#include <QBoxLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFutureWatcher>
#include <QGroupBox>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QtConcurrentRun>
#include <algorithm>
#include <memory>
#include <tuple>

namespace {
    QPixmap thumbnail(const jw::hex_grid& tiles) {
        QPixmap pixmap(68, 68);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        jw::hex_grid_viewport view{{0, 0}, 12, false};
        QRectF bounds;
        for (auto [cell, color] : tiles)
            if (jw::is_color(color)) bounds |= jw::cell_polygon(cell, view).boundingRect();
        painter.translate(34 - bounds.center().x(), 34 - bounds.center().y());
        jw::paint_tiles(painter, tiles, view);
        return pixmap;
    }
}

jw::pattern_gallery::pattern_gallery(QWidget* parent) : QDialog(parent) {
    setObjectName("patternGallery");
    setWindowTitle(tr("Pattern Browser"));
    resize(720, 480);
    auto* layout = new QVBoxLayout(this);
    status_ = new QLabel(this);
    status_->setObjectName("patternStatus");
    auto* controls = new QHBoxLayout;
    layout->addLayout(controls);
    auto* label = new QLabel(tr("Search depth"), this);
    depth_ = new QComboBox(this);
    depth_->setObjectName("patternDepth");
    label->setBuddy(depth_);
    controls->addWidget(label);
    controls->addWidget(depth_);
    controls->addWidget(status_, 1);
    connect(depth_, &QComboBox::currentIndexChanged, this, &pattern_gallery::search_depth);
    auto* groups = new QHBoxLayout;
    layout->addLayout(groups);
    auto add_group = [&](const QString& title, const QString& first, const QString& second,
                         QCheckBox*& first_box, QCheckBox*& second_box) {
        auto* group = new QGroupBox(title, this);
        auto* options = new QHBoxLayout(group);
        first_box = new QCheckBox(first, group);
        second_box = new QCheckBox(second, group);
        for (auto* box : {first_box, second_box}) {
            box->setChecked(true);
            options->addWidget(box);
            connect(box, &QCheckBox::toggled, this, &pattern_gallery::refilter);
        }
        groups->addWidget(group);
    };
    add_group(tr("Placement"), tr("Centered on board"), tr("Off-center"), centered_, off_center_);
    add_group(tr("Stamp moves"), tr("Without edge effects"), tr("With edge effects"), edge_free_, clipped_);
    auto* body = new QHBoxLayout;
    layout->addLayout(body, 1);
    gallery_ = new QListWidget(this);
    gallery_->setAccessibleName(tr("Reachable patterns"));
    gallery_->setViewMode(QListView::IconMode);
    gallery_->setMovement(QListView::Static);
    gallery_->setResizeMode(QListView::Adjust);
    gallery_->setIconSize({68, 68});
    gallery_->setGridSize({148, 102});
    body->addWidget(gallery_, 1);
    auto* details = new QVBoxLayout;
    body->addLayout(details);
    preview_ = new QLabel(this);
    preview_->setObjectName("patternPreview");
    preview_->setAccessibleName(tr("Target placement on the board"));
    preview_->setFixedSize(182, 182);
    details->addWidget(preview_, 0, Qt::AlignHCenter);
    moves_ = new QLabel(this);
    moves_->setObjectName("patternMoves");
    moves_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    moves_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto* move_scroll = new QScrollArea(this);
    move_scroll->setFrameShape(QFrame::NoFrame);
    move_scroll->setWidgetResizable(true);
    move_scroll->setWidget(moves_);
    details->addWidget(move_scroll, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    use_ = buttons->addButton(tr("Use as target"), QDialogButtonBox::AcceptRole);
    use_->setObjectName("usePattern");
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(gallery_, &QListWidget::currentRowChanged, this, &pattern_gallery::select);
    connect(this, &QDialog::finished, this, [this] { stop_.request_stop(); });
}

jw::pattern_gallery::~pattern_gallery() { stop_.request_stop(); }

void jw::pattern_gallery::start(flipper_level level) {
    stop_.request_stop();
    level_ = std::move(level);
    const int max_depth = std::clamp(level_.max_moves.value_or(maximum_pattern_depth), 0, maximum_pattern_depth);
    const QSignalBlocker block(depth_);
    depth_->clear();
    for (int depth = std::min(1, max_depth); depth <= max_depth; ++depth)
        depth_->addItem(depth == 1 ? tr("1 move") : tr("%1 moves").arg(depth), depth);
    depth_->setCurrentIndex(depth_->findData(std::min(default_pattern_depth, max_depth)));
    depth_->setEnabled(depth_->count() > 1);
    results_.clear();
    selected_key_.reset();
    open();
    search_depth();
}

void jw::pattern_gallery::search_depth() {
    stop_.request_stop();
    stop_ = std::stop_source{};
    const int limit = depth_->currentData().toInt();
    searching_ = limit > 0;
    refilter();
    if (limit <= 0) return;
    // Qt retains streamed results until the future ends. Transfer each
    // snapshot's contents to the gallery as soon as the GUI receives it.
    using snapshot = std::shared_ptr<std::vector<found_pattern>>;
    auto* worker = new QFutureWatcher<snapshot>(this);
    auto token = stop_.get_token();
    connect(worker, &QFutureWatcherBase::resultReadyAt, this, [this, worker, token](int index) {
        auto patterns = std::move(*worker->resultAt(index));
        if (!token.stop_requested()) receive(std::move(patterns));
    });
    connect(worker, &QFutureWatcherBase::finished, this, [this, worker, token] {
        worker->deleteLater();
        if (token.stop_requested()) return;
        searching_ = false;
        update_status();
    });
    worker->setFuture(QtConcurrent::run([level = level_, limit, token](QPromise<snapshot>& promise) {
        auto publish = [&](std::vector<found_pattern> patterns) {
            if (!token.stop_requested())
                promise.addResult(std::make_shared<std::vector<found_pattern>>(std::move(patterns)));
        };
        publish(find_patterns(level, limit, token, publish));
    }));
}

void jw::pattern_gallery::receive(std::vector<found_pattern> patterns) {
    // A restarted search can rediscover examples in a different order.
    // Retain the shortest route for each combination of filter choices.
    bool changed = false;
    for (auto& pattern : patterns) {
        auto [it, inserted] = results_.try_emplace(pattern.key, std::move(pattern));
        if (inserted) {
            changed = true;
            continue;
        }
        auto& examples = it->second.examples;
        for (auto& example : pattern.examples) {
            auto old = std::ranges::find_if(examples, [&](const pattern_example& existing) {
                return existing.centered == example.centered && existing.clipped == example.clipped;
            });
            if (old == examples.end()) examples.push_back(std::move(example));
            else if (example.moves.size() < old->moves.size()) *old = std::move(example);
            else continue;
            changed = true;
        }
    }
    if (changed) refilter();
}

jw::pattern_filters jw::pattern_gallery::filters() const {
    return {centered_->isChecked(), off_center_->isChecked(), edge_free_->isChecked(), clipped_->isChecked()};
}

void jw::pattern_gallery::refilter() {
    const QSignalBlocker block(gallery_);
    const int scroll = gallery_->verticalScrollBar()->value();
    const auto choices = filters();
    const int depth = depth_->currentData().toInt();
    std::vector<visible_pattern> next;
    for (const auto& [key, pattern] : results_) {
        if (auto* example = matching_example(pattern, choices, depth))
            next.push_back({key, *example});
    }
    std::ranges::sort(next, {}, [](const visible_pattern& row) {
        return std::tuple{row.example.clipped, row.example.moves.size(), row.key};
    });
    int selection = next.empty() ? -1 : 0;
    for (int i = 0; i < static_cast<int>(next.size()); ++i) {
        const auto& row = next[i];
        if (selected_key_ == row.key) selection = i;
        auto* item = gallery_->item(i);
        if (!item) item = new QListWidgetItem(gallery_);
        if (i >= visible_.size() || visible_[i].key != row.key) {
            const auto& pattern = results_.at(row.key);
            QString label = pattern.rotational ? tr("Rotational symmetry") : tr("Mirror symmetry");
            if (pattern.rotational && pattern.mirrored) label = tr("Rotation + mirror");
            item->setText(label);
            item->setToolTip(label);
            item->setData(Qt::UserRole, row.key);
        }
        if (i >= visible_.size() || visible_[i].example.target != row.example.target)
            item->setIcon(QIcon(thumbnail(row.example.target)));
    }
    while (gallery_->count() > static_cast<int>(next.size()))
        delete gallery_->takeItem(gallery_->count() - 1);
    visible_ = std::move(next);
    gallery_->setCurrentRow(selection);
    select(selection);
    gallery_->verticalScrollBar()->setValue(scroll);
    update_status();
}

void jw::pattern_gallery::update_status() {
    const auto choices = filters();
    const bool placement = choices.centered || choices.off_center;
    const bool stamps = choices.edge_free || choices.clipped;
    const auto range = depth_->currentText();
    QString message;
    if (!placement && !stamps) message = tr("Choose an option in both Placement and Stamp moves.");
    else if (!placement) message = tr("Choose at least one Placement option.");
    else if (!stamps) message = tr("Choose at least one Stamp moves option.");
    else if (depth_->currentData().toInt() == 0) message = tr("No patterns reachable with 0 moves.");
    else if (searching_) message = tr("Searching up to %1\u2026").arg(range);
    else if (results_.empty()) message = tr("No patterns found within %1.").arg(range);
    else if (visible_.empty()) message = tr("No matching patterns within %1.").arg(range);
    else if (visible_.size() == 1) message = tr("1 pattern reachable within %1").arg(range);
    else message = tr("%1 patterns reachable within %2").arg(visible_.size()).arg(range);
    status_->setText(message);
}

const jw::hex_grid& jw::pattern_gallery::selected_target() const {
    return visible_.at(gallery_->currentRow()).example.target;
}

void jw::pattern_gallery::select(int row) {
    use_->setEnabled(row >= 0);
    if (row < 0) {
        preview_->clear();
        moves_->clear();
        return;
    }
    selected_key_ = visible_.at(row).key;
    const auto& example = visible_.at(row).example;
    QPixmap pixmap(preview_->size());
    pixmap.fill(board_background);
    QPainter painter(&pixmap);
    paint_hex_grid(painter, example.target, k_board_sz, {{91, 91}, 11, false});
    painter.end();
    preview_->setPixmap(pixmap);
    QStringList lines;
    for (size_t i = 0; i < example.moves.size(); ++i) lines << move_text(i, example.moves[i]);
    moves_->setText(lines.join('\n'));
}
