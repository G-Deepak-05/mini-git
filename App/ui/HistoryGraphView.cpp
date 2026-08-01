#include "App/ui/HistoryGraphView.h"
#include "App/ui/Theme.h"
#include <QPainter>
#include <QMouseEvent>

HistoryGraphView::HistoryGraphView(QWidget* parent) : QWidget(parent) {
    setMinimumWidth(320);
}

void HistoryGraphView::setRepository(minigit::Repository* repo) {
    repo_ = repo;
    refresh();
}

void HistoryGraphView::refresh() {
    size_t oldCount = commits_.size();
    commits_ = repo_ ? repo_->log() : std::vector<minigit::CommitInfo>{};
    selectedRow_ = -1;
    updateGeometry();

    bool grew = oldCount > 0 && commits_.size() > oldCount;
    // Stop (rather than let run) any in-flight pop-in animation before
    // possibly starting a new one: refresh() can be called again (e.g. a
    // second commit, or a branch switch that also grows the log) before a
    // prior 280ms pop-in finishes. Explicitly stopping and dropping the old
    // pointer here -- instead of leaving it running -- means only ever one
    // nodeAppearAnim_ is alive and driving newestNodeAppear_ at a time.
    if (nodeAppearAnim_) { nodeAppearAnim_->stop(); nodeAppearAnim_ = nullptr; }

    if (grew) {
        newestNodeAppear_ = 0.0;
        nodeAppearAnim_ = new QVariantAnimation(this);
        nodeAppearAnim_->setDuration(280);
        nodeAppearAnim_->setStartValue(0.0);
        nodeAppearAnim_->setEndValue(1.0);
        nodeAppearAnim_->setEasingCurve(QEasingCurve::OutBack);
        connect(nodeAppearAnim_, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
            newestNodeAppear_ = v.toReal();
            update();
        });
        nodeAppearAnim_->start(QAbstractAnimation::DeleteWhenStopped);
    } else {
        newestNodeAppear_ = 1.0;
        update();
    }
}

QSize HistoryGraphView::sizeHint() const {
    return QSize(400, static_cast<int>(commits_.size()) * kRowHeight + 40);
}

int HistoryGraphView::rowAt(int y) const {
    // Node centers are drawn at centerY(r) = kRowHeight/2 + r*kRowHeight (see
    // paintEvent). A plain y / kRowHeight bucket therefore has boundaries at
    // r*kRowHeight, i.e. the midpoint between consecutive node centers, so
    // each row's clickable band [r*kRowHeight, (r+1)*kRowHeight) is centered
    // on that row's own node -- covering its message text above the node and
    // the node itself. (Subtracting kRowHeight/2 before dividing, as an
    // earlier version did, shifts the bucket boundaries onto the node
    // centers themselves and misattributes clicks on a row's own message
    // text, or the top half of its node, to the row above.)
    int row = y / kRowHeight;
    if (row < 0 || row >= static_cast<int>(commits_.size())) return -1;
    return row;
}

void HistoryGraphView::mousePressEvent(QMouseEvent* event) {
    int row = rowAt(event->position().y());
    if (row < 0) return;
    selectedRow_ = row;
    update();
    emit commitSelected(QString::fromStdString(commits_[row].id));
}

void HistoryGraphView::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), QColor(minigit::ui::kBackground));

    if (commits_.empty()) {
        painter.setPen(QColor(minigit::ui::kTextMuted));
        painter.drawText(rect(), Qt::AlignCenter, "No commits yet");
        return;
    }

    int centerY = kRowHeight / 2;
    if (commits_.size() > 1) {
        painter.setPen(QPen(QColor(minigit::ui::kBorder), 2));
        painter.drawLine(kNodeX, centerY, kNodeX,
                          centerY + static_cast<int>(commits_.size() - 1) * kRowHeight);
    }

    for (size_t i = 0; i < commits_.size(); ++i) {
        int y = centerY + static_cast<int>(i) * kRowHeight;
        bool selected = static_cast<int>(i) == selectedRow_;

        qreal appear = (i == 0) ? newestNodeAppear_ : 1.0;
        painter.setOpacity(appear);
        painter.setBrush(QColor(selected ? minigit::ui::kAccentHover : minigit::ui::kAccent));
        painter.setPen(Qt::NoPen);
        int radius = static_cast<int>(kNodeRadius * (0.4 + 0.6 * appear));
        painter.drawEllipse(QPoint(kNodeX, y), radius, radius);
        painter.setOpacity(1.0);

        painter.setPen(QColor(minigit::ui::kText));
        QFont bold = painter.font();
        bold.setBold(true);
        painter.setFont(bold);
        painter.drawText(kNodeX + 24, y - 6, QString::fromStdString(commits_[i].message));

        painter.setPen(QColor(minigit::ui::kTextMuted));
        QFont regular = painter.font();
        regular.setBold(false);
        painter.setFont(regular);
        QString meta = QString("%1 <%2> · %3")
                           .arg(QString::fromStdString(commits_[i].authorName))
                           .arg(QString::fromStdString(commits_[i].authorEmail))
                           .arg(commits_[i].timestamp);
        painter.drawText(kNodeX + 24, y + 12, meta);
    }
}
